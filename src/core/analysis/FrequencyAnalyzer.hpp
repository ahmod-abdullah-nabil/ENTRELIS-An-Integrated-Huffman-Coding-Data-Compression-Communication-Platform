#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace entrelis::core {

using Byte = std::uint8_t;
inline constexpr auto alphabetSize = 256;
using FrequencyTable = std::array<std::uint64_t, alphabetSize>;

class FrequencyAnalyzer
{
public:
    static FrequencyTable analyze(std::span<const Byte> input) noexcept;
};

} // namespace entrelis::core
