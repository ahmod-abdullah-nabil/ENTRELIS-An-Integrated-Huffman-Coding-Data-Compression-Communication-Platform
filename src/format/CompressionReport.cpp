#include "CompressionReport.hpp"

#include "core/tree/HuffmanTree.hpp"

#include <map>
#include <utility>

namespace entrelis::format {

// The merge tree snapshot stores node indices so it can outlive the builder's pointers.
void CompressionReport::captureTree(const core::HuffmanTree& built)
{
    std::vector<CompressionTreeNode> nodes;
    nodes.reserve(built.nodeCount());
    std::map<const core::HuffmanNode*, std::size_t> ids;
    // Each merge appends its parent after both children already have indices.
    for (std::size_t i = 0; i < built.nodeCount(); ++i) {
        const auto& node = built.nodeAt(i);
        ids.emplace(&node, i);
        if (node.left) {
            nodes.push_back({node.frequency, {}, ids.at(node.left), ids.at(node.right)});
        } else {
            nodes.push_back({node.frequency, node.minimumSymbol, {}, {}});
        }
    }
    tree = std::move(nodes);
    root = tree.empty() ? std::nullopt : std::optional{tree.size() - 1};
}

} // namespace entrelis::format
