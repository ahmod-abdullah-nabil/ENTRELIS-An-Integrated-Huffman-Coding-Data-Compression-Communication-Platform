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

    // Leaves in byte order, then parents in the order the builder merged them.
    std::size_t nodeCount() const noexcept { return nodes_.size(); }
    const HuffmanNode& nodeAt(std::size_t index) const { return *nodes_.at(index); }

private:
    friend class HuffmanTreeBuilder;
    std::vector<std::unique_ptr<HuffmanNode>> nodes_;
};

} // namespace entrelis::core
