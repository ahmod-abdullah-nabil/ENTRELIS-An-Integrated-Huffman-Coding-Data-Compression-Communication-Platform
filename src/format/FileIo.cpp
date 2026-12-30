#include "FileIo.hpp"

#include <random>

namespace entrelis::format::detail {
namespace fs = std::filesystem;

std::ifstream openInput(const fs::path& path)
{
    if (!fs::is_regular_file(path)) {
        throw fs::filesystem_error("Source must be a regular file", path, std::make_error_code(std::errc::invalid_argument));
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::ios_base::failure("Cannot open input file");
    }
    return input;
}

std::span<const core::Byte> readChunk(std::ifstream& input, Buffer& buffer)
{
    input.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
    if (input.bad() || (input.fail() && !input.eof())) {
        throw std::ios_base::failure("Cannot read input file");
    }
    return std::span(buffer).first(static_cast<std::size_t>(input.gcount()));
}

void writeBytes(std::ostream& output, std::span<const core::Byte> bytes)
{
    if (!bytes.empty() && !output.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()))) {
        throw std::ios_base::failure("Cannot write temporary output");
    }
}

StagedOutput::StagedOutput(const fs::path& destination, const Replacement& replacement, const fs::path& source)
    : replacement_(replacement)
{
    if (destination.empty() || destination.filename().empty()) {
        throw fs::filesystem_error("Invalid destination path", destination, std::make_error_code(std::errc::invalid_argument));
    }
    const auto absolute = fs::absolute(destination);
    destination_ = fs::canonical(absolute.parent_path()) / absolute.filename();
    if (replacement_) {
        if (*replacement_ != ExistingFile::inspect(destination_)) {
            throw std::runtime_error("Destination changed. Choose the output file again.");
        }
        if (!source.empty() && fs::equivalent(source, destination_)) {
            throw std::runtime_error("Choose an output file different from the input file.");
        }
    } else if (fs::exists(fs::symlink_status(destination_))) {
        throw fs::filesystem_error("Destination already exists", destination_, std::make_error_code(std::errc::file_exists));
    }
    std::random_device random;
    for (int attempt = 0; attempt < 32; ++attempt) {
        auto directory = destination_.parent_path() /
            (".entrelis-" + std::to_string(random()) + "-" + std::to_string(random()));
        auto temporary = directory / "output.tmp";
        if (!fs::create_directory(directory)) {
            continue;
        }
        directory_ = std::move(directory);
        temporary_ = std::move(temporary);
        try {
            output_.open(temporary_, std::ios::binary);
            if (!output_) {
                throw std::ios_base::failure("Cannot open temporary output");
            }
        } catch (...) {
            cleanup();
            throw;
        }
        return;
    }
    throw fs::filesystem_error("Cannot reserve temporary output directory", destination_,
        std::make_error_code(std::errc::file_exists));
}

StagedOutput::~StagedOutput()
{
    cleanup();
}

void StagedOutput::cleanup() noexcept
{
    if (output_.is_open()) {
        output_.close();
    }
    std::error_code ignored;
    if (!temporary_.empty()) {
        fs::remove(temporary_, ignored);
    }
    if (!directory_.empty()) {
        fs::remove(directory_, ignored);
    }
}

std::ostream& StagedOutput::stream() noexcept
{
    return output_;
}

// Safe output save - publish the staged file after checking the approved destination.
void StagedOutput::publish()
{
    output_.close();
    if (!output_) {
        throw std::ios_base::failure("Cannot finalize temporary output");
    }
    if (replacement_) {
        if (*replacement_ != ExistingFile::inspect(destination_)) {
            throw std::runtime_error("Destination changed while saving. Choose the output file again.");
        }
        fs::rename(temporary_, destination_);
    } else {
        // A new destination may have appeared since the save dialog closed.
        fs::create_hard_link(temporary_, destination_);
    }
}

} // namespace entrelis::format::detail

namespace entrelis::format {

ExistingFile ExistingFile::inspect(const std::filesystem::path& path)
{
    namespace fs = std::filesystem;
    const auto absolute = fs::absolute(path);
    const auto target = fs::canonical(absolute.parent_path()) / absolute.filename();
    if (!fs::is_regular_file(fs::symlink_status(target))) {
        throw std::runtime_error("Only an existing regular file can be replaced.");
    }
    return {target, fs::file_size(target), fs::last_write_time(target)};
}

void writeFile(const std::filesystem::path& destination, std::span<const core::Byte> bytes,
    const Replacement& replacement)
{
    detail::StagedOutput output(destination, replacement);
    detail::writeBytes(output.stream(), bytes);
    output.publish();
}

void copyFile(const std::filesystem::path& source, const std::filesystem::path& destination,
    const Replacement& replacement)
{
    auto input = detail::openInput(source);
    detail::StagedOutput output(destination, replacement, source);
    detail::Buffer buffer;
    while (!input.eof()) {
        detail::writeBytes(output.stream(), detail::readChunk(input, buffer));
    }
    output.publish();
}

} // namespace entrelis::format
