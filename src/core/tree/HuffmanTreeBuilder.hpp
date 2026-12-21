#pragma once

#include "HuffmanTree.hpp"

namespace entrelis::core {

class HuffmanTreeBuilder
{
public:
    static HuffmanTree build(const FrequencyTable& frequencies);
};

} // namespace entrelis::core
