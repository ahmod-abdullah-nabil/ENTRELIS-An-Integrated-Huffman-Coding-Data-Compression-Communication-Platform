#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

namespace entrelis::core {

struct HuffmanNode
{
    std::uint64_t frequency;
    Byte minimumSymbol;
    const HuffmanNode* left = nullptr;
    const HuffmanNode* right = nullptr;
};

} // namespace entrelis::core
