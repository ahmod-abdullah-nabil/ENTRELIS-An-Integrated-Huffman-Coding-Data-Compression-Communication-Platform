#include "core/statistics/CompressionStatistics.hpp"
#include "format/ArchiveName.hpp"
#include "format/FileCompressor.hpp"
#include "format/FileDecompressor.hpp"

#include <charconv>
#include <iomanip>
#include <iostream>
#include <span>
#include <sstream>
#include <string_view>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

namespace fs = std::filesystem;
using entrelis::format::CompressionReport;

#ifdef _WIN32
// The arguments passed to main() lose any character outside the active Windows code page.
std::vector<fs::path> arguments(int, char**)
{
    int count = 0;
    const std::unique_ptr<LPWSTR, decltype(&LocalFree)> values(CommandLineToArgvW(GetCommandLineW(), &count), &LocalFree);
    if (!values) { throw std::runtime_error("Cannot read the command line"); }
    return {values.get(), values.get() + count};
}

class Utf8Console
{
public:
    Utf8Console() { SetConsoleOutputCP(CP_UTF8); }
    ~Utf8Console() { SetConsoleOutputCP(previous_); }
    Utf8Console(const Utf8Console&) = delete;
    Utf8Console& operator=(const Utf8Console&) = delete;

private:
    UINT previous_ = GetConsoleOutputCP();
};
#else
std::vector<fs::path> arguments(int argc, char** argv) { return {argv, argv + argc}; }
struct Utf8Console {};
#endif

int usage()
{
    std::cerr << "Usage\n"
                 "  entrelis_cli analyze INPUT\n"
                 "  entrelis_cli encode INPUT ARCHIVE.huf\n"
                 "  entrelis_cli decode ARCHIVE.huf OUTPUT_OR_FOLDER [MAX_BYTES]\n"
                 "  entrelis_cli compare INPUT...\n";
    return 2;
}

void printReport(const CompressionReport& report)
{
    std::cout << "Original bytes\t" << report.originalSize
              << "\nPayload bits\t" << report.payloadBits
              << "\nHeader bytes\t" << report.headerSize()
              << "\nArchive bytes\t" << report.archiveSize()
              << "\nByte\tCount\tLength\tCanonical code\n";
    for (std::size_t i = 0; i < report.frequencies.size(); ++i) {
        if (!report.frequencies[i]) { continue; }
        const auto& code = report.codes[i];
        std::cout << i << '\t' << report.frequencies[i] << '\t' << code.size() << '\t';
        for (const auto bit : code) { std::cout << (bit ? '1' : '0'); }
        std::cout << '\n';
    }
}

std::string decimal(double value, int digits)
{
    std::ostringstream text;
    text << std::fixed << std::setprecision(digits) << value;
    return text.str();
}

// A Markdown table, so the output can be pasted into a report.
void compare(std::span<const fs::path> sources)
{
    std::vector<std::shared_ptr<const CompressionReport>> reports;
    for (const auto& source : sources) { reports.push_back(entrelis::format::FileCompressor{}.analyze(source)); }
    std::cout << "| File | Original (B) | Symbols | Entropy (bits/byte) | Average code (bits/byte) | Efficiency | "
                 "Payload (B) | Header (B) | Archive (B) | Saved |\n"
                 "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n";
    for (std::size_t i = 0; i < reports.size(); ++i) {
        const auto& report = *reports[i];
        const auto original = static_cast<double>(report.originalSize);
        const auto entropy = entrelis::core::entropy(report.frequencies);
        const auto average = original > 0 ? static_cast<double>(report.payloadBits) / original : 0;
        std::cout << "| " << entrelis::format::toUtf8(sources[i].filename()) << " | " << report.originalSize << " | "
                  << report.uniqueSymbols() << " | " << decimal(entropy, 4) << " | " << decimal(average, 4) << " | "
                  << (average > 0 ? decimal(100 * entropy / average, 2) + '%' : "n/a") << " | "
                  << report.payloadSize() << " | " << report.headerSize() << " | " << report.archiveSize() << " | "
                  << (original > 0 ? decimal(100 * (1 - static_cast<double>(report.archiveSize()) / original), 1) + '%' : "n/a")
                  << " |\n";
    }
}

// Decoding into a folder restores the name stored in the archive.
fs::path decodeInto(const fs::path& archive, const fs::path& destination, std::uint64_t limit)
{
    if (!fs::is_directory(destination)) {
        const auto header = entrelis::format::FileDecompressor{}.decompress(archive, destination, limit);
        std::cout << "CRC32 verified, recovered " << header.originalSize << " bytes.\n";
        return destination;
    }
    const auto name = entrelis::format::FileDecompressor{}.inspect(archive, limit).originalName;
    if (name.empty()) { throw std::invalid_argument("The archive has no stored filename. Choose an output filename."); }
    return decodeInto(archive, destination / entrelis::format::fromUtf8(name), limit);
}

// Command-line interface - route analyze, encode, decode, and compare to the file codec.
int run(std::span<const fs::path> args)
{
    if (args.size() < 3) { return usage(); }
    const auto command = args[1].string();
    if (command == "analyze" && args.size() == 3) {
        printReport(*entrelis::format::FileCompressor{}.analyze(args[2]));
    } else if (command == "encode" && args.size() == 4) {
        printReport(*entrelis::format::FileCompressor{}.compressWithReport(args[2], args[3]));
    } else if (command == "decode" && (args.size() == 4 || args.size() == 5)) {
        std::uint64_t limit = 256ull * 1024 * 1024;
        if (args.size() == 5) {
            const auto value = entrelis::format::toUtf8(args[4]);
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, limit);
            if (parsed.ec != std::errc{} || parsed.ptr != end) { return usage(); }
        }
        const auto output = decodeInto(args[2], args[3], limit);
        std::cout << "Saved " << entrelis::format::toUtf8(output) << '\n';
    } else if (command == "compare") {
        compare(args.subspan(2));
    } else {
        return usage();
    }
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    [[maybe_unused]] const Utf8Console console;
    try {
        return run(arguments(argc, argv));
    } catch (const fs::filesystem_error& error) {
        // what() uses the active code page, so print the paths separately as UTF-8.
        std::cerr << "ENTRELIS: " << error.code().message();
        for (const auto& path : {error.path1(), error.path2()}) {
            if (!path.empty()) { std::cerr << ": " << entrelis::format::toUtf8(path); }
        }
        std::cerr << '\n';
    } catch (const std::exception& error) {
        std::cerr << "ENTRELIS: " << error.what() << '\n';
    }
    return 1;
}
