#include "HuffmanTree.hpp"

namespace entrelis::core {
namespace {

void collectLengths(const HuffmanNode& node, std::uint16_t depth, CodeLengths& lengths) noexcept
{
    if (!node.left) {
        // A one-symbol alphabet still needs one bit per occurrence; zero means absent.
        lengths[node.minimumSymbol] = depth == 0 ? 1 : depth;
        return;
    }
    collectLengths(*node.left, depth + 1, lengths);
    collectLengths(*node.right, depth + 1, lengths);
}

} // namespace

const HuffmanNode* HuffmanTree::root() const noexcept
{
    return nodes_.empty() ? nullptr : nodes_.back().get();
}

// Code lengths - derive lengths from the merge tree before assigning canonical bits.
CodeLengths HuffmanTree::codeLengths() const noexcept
{
    CodeLengths lengths{};
    if (const auto* node = root()) {
        collectLengths(*node, 0, lengths);
    }
    return lengths;
}

} // namespace entrelis::core
