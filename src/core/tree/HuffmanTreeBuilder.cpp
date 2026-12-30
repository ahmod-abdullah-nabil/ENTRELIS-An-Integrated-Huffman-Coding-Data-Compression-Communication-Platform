#include "HuffmanTreeBuilder.hpp"

#include <algorithm>
#include <limits>
#include <queue>
#include <stdexcept>
#include <tuple>

namespace entrelis::core {

// Huffman tree - use a priority queue to merge the two smallest counts at each step.
HuffmanTree HuffmanTreeBuilder::build(const FrequencyTable& frequencies)
{
    HuffmanTree tree;
    // Break frequency ties by the smallest byte in the subtree so merges are reproducible.
    const auto key = [&tree](std::size_t index) {
        const auto& node = *tree.nodes_[index];
        return std::tuple{node.frequency, node.minimumSymbol, index};
    };
    const auto greater = [&key](std::size_t lhs, std::size_t rhs) { return key(lhs) > key(rhs); };
    std::priority_queue<std::size_t, std::vector<std::size_t>, decltype(greater)> queue(greater);
    const auto add = [&](HuffmanNode node) {
        tree.nodes_.push_back(std::make_unique<HuffmanNode>(node));
        queue.push(tree.nodes_.size() - 1);
    };
    for (std::size_t symbol = 0; symbol < frequencies.size(); ++symbol) {
        if (frequencies[symbol] != 0) {
            add({frequencies[symbol], static_cast<Byte>(symbol)});
        }
    }
    const auto pop = [&] {
        const auto* node = tree.nodes_[queue.top()].get();
        queue.pop();
        return node;
    };
    while (queue.size() > 1) {
        const auto* left = pop();
        const auto* right = pop();
        if (right->frequency > std::numeric_limits<std::uint64_t>::max() - left->frequency) {
            throw std::overflow_error("Huffman tree frequency sum exceeds uint64_t");
        }
        add({left->frequency + right->frequency, std::min(left->minimumSymbol, right->minimumSymbol), left, right});
    }
    return tree;
}

} // namespace entrelis::core
