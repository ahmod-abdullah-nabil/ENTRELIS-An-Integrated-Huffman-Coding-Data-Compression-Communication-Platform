#include "HuffmanLab.hpp"

#include "Inspection.hpp"
#include "StationFiles.hpp"
#include "core/coding/CanonicalCodeGenerator.hpp"
#include "core/tree/HuffmanTreeBuilder.hpp"

#include <map>
#include <stdexcept>

namespace entrelis::application {

MergeLesson buildLesson(const core::FrequencyTable& counts)
{
    const auto tree = core::HuffmanTreeBuilder::build(counts);
    auto canonical = std::make_shared<format::CompressionReport>();
    canonical->frequencies = counts;
    canonical->originalSize = tree.root() ? tree.root()->frequency : 0;
    canonical->codes = core::CanonicalCodeGenerator::generate(tree.codeLengths());
    MergeLesson lesson{{}, canonical->uniqueSymbols(), canonical};
    std::map<const core::HuffmanNode*, std::size_t> ids;
    for (std::size_t i = 0; i < tree.nodeCount(); ++i) {
        const auto& node = tree.nodeAt(i);
        ids.emplace(&node, i);
        if (node.left) {
            lesson.nodes.push_back({node.frequency, {}, ids.at(node.left), ids.at(node.right)});
        } else {
            lesson.nodes.push_back({node.frequency, node.minimumSymbol, {}, {}});
            canonical->payloadBits += node.frequency * canonical->codes[node.minimumSymbol].size();
        }
    }
    return lesson;
}

std::vector<std::size_t> MergeLesson::queue(std::size_t merges) const
{
    if (nodes.empty()) { return {}; }
    if (merges >= leaves - 1) { return {nodes.size() - 1}; }
    // The builder removes children in priority order. Future removals of
    // already-created nodes give the exact queue, including ties.
    std::vector<std::size_t> result;
    const auto next = leaves + merges;
    for (auto i = next; i < nodes.size(); ++i) {
        for (auto id : {*nodes[i].left, *nodes[i].right}) {
            if (id < next) { result.push_back(id); }
        }
    }
    return result;
}

PlaygroundInput encodePlayground(const QString& text)
{
    if (text.size() > 512 || text.toUtf8().size() > 512) {
        throw std::length_error("Use up to 512 UTF-8 bytes in the playground.");
    }
    PlaygroundInput result{encodeMessage(text), {}};
    const auto& report = *result.report;
    for (std::uint64_t i = 0; i < report.payloadBits; ++i) {
        const auto byte = report.payloadPreview[i / 8];
        result.bits.append((byte & (0x80 >> (i % 8))) ? '1' : '0');
    }
    return result;
}

DecodedBits decodePlayground(const format::CompressionReport& report, QStringView bits)
{
    // Edited streams have no declared output size. Walk the same canonical
    // tree as the inspector and retain the editor offsets of complete codes.
    DecodedBits result;
    if (bits.size() > 8192) {
        result.error = QStringLiteral("Use up to 8,192 characters in the bit editor.");
        return result;
    }
    const auto nodes = canonicalTree(report);
    std::size_t id = 0;
    int begin = -1;
    for (int i = 0; i < bits.size(); ++i) {
        if (bits[i].isSpace()) { continue; }
        if (bits[i] != '0' && bits[i] != '1') {
            result.error = QStringLiteral("Expected 0 or 1 at position %1.").arg(i + 1);
            return result;
        }
        if (nodes.empty()) {
            result.error = QStringLiteral("Enter source text to define a codebook.");
            return result;
        }
        if (begin < 0) { begin = i; }
        const auto edge = bits[i] == '0' ? nodes[id].left : nodes[id].right;
        if (!edge) {
            result.error = QStringLiteral("No branch for the bit at position %1.").arg(i + 1);
            return result;
        }
        id = *edge;
        if (nodes[id].symbol) {
            result.bytes.append(static_cast<char>(*nodes[id].symbol));
            result.ranges.push_back({begin, i + 1});
            id = 0;
            begin = -1;
        }
    }
    if (id != 0) { result.error = QStringLiteral("Incomplete code at the end. Add another bit."); }
    return result;
}

} // namespace entrelis::application
