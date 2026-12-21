#pragma once

#include "HuffmanNode.hpp"
#include "core/coding/CanonicalCode.hpp"

#include <memory>

namespace entrelis::core {

class HuffmanTree
{
public:
    const HuffmanNode* root() const noexcept;
    CodeLengths codeLengths() const noexcept;

private:
    friend class HuffmanTreeBuilder;
    std::vector<std::unique_ptr<HuffmanNode>> nodes_;
};

} // namespace entrelis::core
