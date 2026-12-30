#include "FrequencyAnalyzer.hpp"

namespace entrelis::core {

// Frequency counting - count all 256 possible byte values, not Unicode characters.
FrequencyTable FrequencyAnalyzer::analyze(std::span<const Byte> input) noexcept
{
    static_assert(sizeof(std::size_t) <= sizeof(std::uint64_t));
    FrequencyTable frequencies{};
    for (const auto byte : input) {
        ++frequencies[byte];
    }
    return frequencies;
}

} // namespace entrelis::core
