#include "FrequencyAnalyzer.hpp"

namespace entrelis::core {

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
