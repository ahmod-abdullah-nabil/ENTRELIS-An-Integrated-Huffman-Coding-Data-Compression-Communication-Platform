#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

#include <cstdint>
#include <optional>

namespace entrelis::core {

struct CompressionStatistics
{
    std::uint64_t originalSize;
    std::uint64_t payloadSize;
    std::uint64_t payloadBits;
    long double spaceSaved;
    std::optional<long double> compressionRatio;
    std::optional<long double> percentageReduction;
    std::optional<long double> averageCodeLength;

    static CompressionStatistics calculate(std::uint64_t originalSize, std::uint64_t payloadBits) noexcept;
};

// Shannon entropy in bits per byte: the lower bound for any code that maps one byte at a time.
double entropy(const FrequencyTable& frequencies) noexcept;

} // namespace entrelis::core
