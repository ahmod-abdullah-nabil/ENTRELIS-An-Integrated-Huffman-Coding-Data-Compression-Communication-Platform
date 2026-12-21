#include "CompressionStatistics.hpp"

#include "core/bitstream/BitReader.hpp"

#include <cmath>

namespace entrelis::core {

CompressionStatistics CompressionStatistics::calculate(std::uint64_t originalSize, std::uint64_t payloadBits) noexcept
{
    const auto payloadSize = bytesForBits(payloadBits);
    const auto saved = originalSize >= payloadSize ? static_cast<long double>(originalSize - payloadSize)
                                                    : -static_cast<long double>(payloadSize - originalSize);
    if (originalSize == 0) {
        return {originalSize, payloadSize, payloadBits, saved, {}, {}, {}};
    }
    const auto original = static_cast<long double>(originalSize);
    return {originalSize, payloadSize, payloadBits, saved, payloadSize / original,
        100 * (saved / original), payloadBits / original};
}

double entropy(const FrequencyTable& frequencies) noexcept
{
    double total = 0;
    for (const auto count : frequencies) { total += static_cast<double>(count); }
    double result = 0;
    for (const auto count : frequencies) {
        if (count == 0) { continue; }
        const auto probability = static_cast<double>(count) / total;
        result -= probability * std::log2(probability);
    }
    return result;
}

} // namespace entrelis::core
