#include "FileCompressor.hpp"

#include "ArchiveName.hpp"
#include "Crc32.hpp"
#include "FileIo.hpp"
#include "HufSerializer.hpp"
#include "core/bitstream/BitWriter.hpp"
#include "core/coding/CanonicalCodeGenerator.hpp"
#include "core/tree/HuffmanTreeBuilder.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

namespace entrelis::format {
namespace {

class Pipeline
{
public:
    explicit Pipeline(CompressionObserver* observer) : observer_(observer) {}
    ~Pipeline() { if (active_) notify(CompressionStageState::Failed); }
    void start(CompressionStage stage) noexcept
    {
        stage_ = stage;
        active_ = true;
        notify(CompressionStageState::Running);
    }
    void complete() noexcept
    {
        active_ = false;
        notify(CompressionStageState::Completed);
    }

private:
    void notify(CompressionStageState state) noexcept { if (observer_) observer_->stageChanged(stage_, state); }
    CompressionObserver* observer_;
    CompressionStage stage_{};
    bool active_{};
};

// Streaming file compression - analyze on the first pass and encode on the second if saving.
// FrequencyAnalyzer::analyze counts each chunk; HuffmanTreeBuilder::build derives the tree
// whose code lengths drive CanonicalCodeGenerator::generate in both modes.
CompressionSnapshot compressFile(const std::filesystem::path& source, const std::filesystem::path* destination,
                                 bool capture, CompressionObserver* observer, const Replacement& replacement = {})
{
    using Stage = CompressionStage;
    const auto started = std::chrono::steady_clock::now();
    Pipeline pipeline(observer);
    pipeline.start(Stage::Load);
    auto input = detail::openInput(source);
    pipeline.complete();

    pipeline.start(Stage::Analyze);
    detail::Buffer buffer;
    core::FrequencyTable frequencies{};
    HufFileHeader header;
    header.originalName = portableName(source);
    Crc32 originalCrc;
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    while (!input.eof()) {
        const auto chunk = detail::readChunk(input, buffer);
        if (chunk.size() > max - header.originalSize) {
            throw std::overflow_error("Original file size exceeds the format limit");
        }
        header.originalSize += chunk.size();
        const auto counts = core::FrequencyAnalyzer::analyze(chunk);
        for (std::size_t i = 0; i < counts.size(); ++i) {
            frequencies[i] += counts[i];
        }
        originalCrc.update(chunk);
    }
    header.crc32 = originalCrc.value();
    pipeline.complete();

    pipeline.start(Stage::BuildTree);
    const auto tree = core::HuffmanTreeBuilder::build(frequencies);
    header.codeLengths = tree.codeLengths();
    pipeline.complete();

    pipeline.start(Stage::GenerateCodes);
    // Frequency times code length gives the exact payload size without writing any bits.
    for (std::size_t i = 0; i < frequencies.size(); ++i) {
        const auto length = header.codeLengths[i];
        if (length == 0) {
            continue;
        }
        if (frequencies[i] > (max - header.payloadBits) / length) {
            throw std::overflow_error("Encoded bit count exceeds the format limit");
        }
        header.payloadBits += frequencies[i] * length;
    }
    auto codes = core::CanonicalCodeGenerator::generate(header.codeLengths);
    pipeline.complete();

    auto report = capture ? std::make_shared<CompressionReport>() : nullptr;
    if (report) {
        report->originalSize = header.originalSize;
        report->payloadBits = header.payloadBits;
        report->crc32 = header.crc32;
        report->originalName = header.originalName;
        report->frequencies = frequencies;
        report->captureTree(tree);
        if (destination) { report->outputPath = std::filesystem::absolute(*destination); }
    }
    if (!destination) {
        report->codes = std::move(codes);
        report->duration = std::chrono::steady_clock::now() - started;
        return report;
    }

    pipeline.start(Stage::Encode);
    detail::StagedOutput output(*destination, replacement, source);
    // Write metadata from HufSerializer::serialize before BitWriter packs the payload on the second pass.
    detail::writeBytes(output.stream(), HufSerializer::serialize(header));

    input.clear();
    if (!input.seekg(0)) {
        throw std::ios_base::failure("Cannot rewind compression source");
    }
    core::BitWriter writer;
    const auto capturePreview = [&] {
        if (report && report->payloadPreview.empty()) {
            const auto bytes = writer.bufferedBytes();
            const auto prefix = bytes.first(std::min(bytes.size(), CompressionReport::previewLimit));
            report->payloadPreview.assign(prefix.begin(), prefix.end());
        }
    };
    Crc32 secondCrc;
    std::size_t bufferedBits = 0;
    while (!input.eof()) {
        const auto chunk = detail::readChunk(input, buffer);
        for (const auto symbol : chunk) {
            if (frequencies[symbol] == 0) {
                throw std::runtime_error("Compression source changed between passes");
            }
            --frequencies[symbol];
            writer.writeBits(codes[symbol]);
            bufferedBits += codes[symbol].size();
            if (bufferedBits / 8 >= detail::chunkSize) {
                capturePreview();
                writer.flushCompleteBytes(output.stream());
                bufferedBits %= 8;
            }
        }
        secondCrc.update(chunk);
    }
    // Matching frequencies alone would not detect reordered bytes between passes.
    if (writer.bitCount() != header.payloadBits || secondCrc.value() != header.crc32) {
        throw std::runtime_error("Compression source changed between passes");
    }
    capturePreview();
    // Write the final byte with zero padding; the header counts only meaningful bits.
    detail::writeBytes(output.stream(), std::move(writer).takeBytes());
    if (report) {
        report->codes = std::move(codes);
    }
    pipeline.complete();

    pipeline.start(Stage::Save);
    output.publish();
    if (report) {
        report->duration = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started);
    }
    pipeline.complete();
    return report;
}

} // namespace

void FileCompressor::compress(const std::filesystem::path& source, const std::filesystem::path& destination) const
{
    compressFile(source, &destination, false, nullptr);
}

// Build Tree backend - run the file pipeline without an output destination.
CompressionSnapshot FileCompressor::analyze(const std::filesystem::path& source) const
{
    return compressFile(source, nullptr, true, nullptr);
}

// Encode backend - write the archive and return the report used by the UI.
CompressionSnapshot FileCompressor::compressWithReport(const std::filesystem::path& source,
    const std::filesystem::path& destination, CompressionObserver* observer, const Replacement& replacement) const
{
    return compressFile(source, &destination, true, observer, replacement);
}

} // namespace entrelis::format
