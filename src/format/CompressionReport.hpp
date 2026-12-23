#pragma once

#include "HufFileHeader.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>

namespace entrelis::core { class HuffmanTree; }

namespace entrelis::format {

enum class CompressionStage { Load, Analyze, BuildTree, GenerateCodes, Encode, Save };
enum class CompressionStageState { Running, Completed, Failed };

class CompressionObserver
{
public:
    virtual ~CompressionObserver() = default;
    virtual void stageChanged(CompressionStage stage, CompressionStageState state) noexcept = 0;
};

struct CompressionTreeNode
{
    using Id = std::size_t;
    std::uint64_t frequency;
    std::optional<core::Byte> symbol;
    std::optional<Id> left;
    std::optional<Id> right;
};

struct CompressionReport
{
    static constexpr std::size_t previewLimit = 256;
    std::uint64_t originalSize{};
    std::uint64_t payloadBits{};
    std::uint32_t crc32{};
    core::FrequencyTable frequencies{};
    core::CanonicalCodeTable codes;
    // Leaves in byte order followed by parents in merge order. Imported
    // archives carry lengths only and have no construction snapshot.
    std::vector<CompressionTreeNode> tree;
    std::optional<CompressionTreeNode::Id> root;
    std::vector<core::Byte> payloadPreview;
    std::chrono::nanoseconds duration{};
    std::filesystem::path outputPath;
    std::uint16_t version = HufFileHeader::currentVersion;
    std::uint16_t flags{};
    std::string originalName;

    void captureTree(const core::HuffmanTree& built);

    std::uint64_t payloadSize() const noexcept { return payloadBits / 8 + (payloadBits % 8 != 0); }
    HufFileHeader header() const
    {
        HufFileHeader result{version, flags, originalSize, payloadBits, crc32, {}, originalName};
        for (std::size_t i = 0; i < codes.size(); ++i) {
            result.codeLengths[i] = static_cast<std::uint16_t>(codes[i].size());
        }
        return result;
    }
    std::uint64_t headerSize() const { return header().size(); }
    std::uint64_t archiveSize() const { return headerSize() + payloadSize(); }
    std::size_t uniqueSymbols() const noexcept
    {
        return static_cast<std::size_t>(std::ranges::count_if(frequencies, [](auto count) { return count != 0; }));
    }
};

// Analysis snapshots have no output path or captured payload.
using CompressionSnapshot = std::shared_ptr<const CompressionReport>;

} // namespace entrelis::format
