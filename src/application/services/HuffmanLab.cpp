#include "HuffmanLab.hpp"

#include "Inspection.hpp"
#include "StationFiles.hpp"
#include "core/coding/CanonicalCodeGenerator.hpp"
#include "core/tree/HuffmanTreeBuilder.hpp"

#include <stdexcept>
#include <QCoreApplication>

namespace entrelis::application {

// Tree Construction - reuse or reconstruct merge history without replacing stored codes.
MergeLesson buildLesson(const format::CompressionSnapshot& report)
{
    if (report && report->root) { return {report->uniqueSymbols(), report}; }

    // Samples and imported archives have no merge history. Reconstruct
    // it from observed counts without modifying the stored codebook.
    auto canonical = std::make_shared<format::CompressionReport>();
    if (report) { canonical->frequencies = report->frequencies; }
    const auto tree = core::HuffmanTreeBuilder::build(canonical->frequencies);
    canonical->captureTree(tree);
    canonical->originalSize = tree.root() ? tree.root()->frequency : 0;
    canonical->codes = core::CanonicalCodeGenerator::generate(tree.codeLengths());
    for (std::size_t i = 0; i < canonical->codes.size(); ++i) {
        canonical->payloadBits += canonical->frequencies[i] * canonical->codes[i].size();
    }
    return {canonical->uniqueSymbols(), canonical};
}

// Priority queue replay - reconstruct the queue at the selected merge step.
std::vector<std::size_t> MergeLesson::queue(std::size_t merges) const
{
    if (!leaves) { return {}; }
    const auto& tree = nodes();
    if (merges >= leaves - 1) { return {tree.size() - 1}; }
    // The builder removes children in priority order. Future removals of
    // already-created nodes give the exact queue, including ties.
    std::vector<std::size_t> result;
    const auto next = leaves + merges;
    for (auto i = next; i < tree.size(); ++i) {
        for (auto id : {*tree[i].left, *tree[i].right}) {
            if (id < next) { result.push_back(id); }
        }
    }
    return result;
}

// Playground source editor - rebuild the codebook and initial bits when the text changes.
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

// Playground bit editor - keep the codebook fixed and trace the edited bits.
DecodedBits decodePlayground(const format::CompressionReport& report, QStringView bits)
{
    // Edited streams have no declared output size. Walk the same canonical
    // tree as the inspector and retain the editor offsets of complete codes.
    DecodedBits result;
    if (bits.size() > 8192) {
        result.error = QCoreApplication::translate("Playground", "Use up to 8,192 characters in the bit editor.");
        return result;
    }
    const auto nodes = canonicalTree(report);
    std::size_t id = 0;
    int begin = -1;
    for (int i = 0; i < bits.size(); ++i) {
        if (bits[i].isSpace()) { continue; }
        if (bits[i] != '0' && bits[i] != '1') {
            result.error = QCoreApplication::translate("Playground", "Expected 0 or 1 at position %1.").arg(i + 1);
            return result;
        }
        if (nodes.empty()) {
            result.error = QCoreApplication::translate("Playground", "Enter source text to define a codebook.");
            return result;
        }
        if (begin < 0) { begin = i; }
        const auto edge = bits[i] == '0' ? nodes[id].left : nodes[id].right;
        if (!edge) {
            result.error = QCoreApplication::translate("Playground", "No branch for the bit at position %1.").arg(i + 1);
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
    if (id != 0) {
        result.error = QCoreApplication::translate("Playground", "Incomplete code at the end. Add another bit.");
    }
    return result;
}

} // namespace entrelis::application
