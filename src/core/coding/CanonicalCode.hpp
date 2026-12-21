#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

#include <vector>

namespace entrelis::core {

inline constexpr auto maximumCodeLength = alphabetSize - 1;
using CodeLengths = std::array<std::uint16_t, alphabetSize>;
using CanonicalCode = std::vector<Byte>;
using CanonicalCodeTable = std::array<CanonicalCode, alphabetSize>;

} // namespace entrelis::core
