#include "Inspection.hpp"
#include "core/coding/CanonicalCodeGenerator.hpp"

#include <stdexcept>

namespace entrelis::application {

// Analytics and Overview - distinguish full archive savings from payload statistics.
Inspection inspect(const format::CompressionReport& report)
{
    Inspection result{core::CompressionStatistics::calculate(report.originalSize, report.payloadBits)};
    if (report.originalSize == 0) { return result; }
    result.archiveReduction = 100.0 * (1.0 - double(report.archiveSize()) / double(report.originalSize));
    for (std::size_t i = 0; i < report.codes.size(); ++i) {
        result.depth = std::max(result.depth, report.codes[i].size());
    }
    result.entropy = core::entropy(report.frequencies);
    return result;
}

// Prefix-free badge - confirm the codes match a valid canonical assignment.
bool hasVerifiedCodebook(const format::CompressionReport& report)
{
    if (!report.originalSize) { return false; }
    for (std::size_t i = 0; i < report.codes.size(); ++i) {
        if (report.frequencies[i] && report.codes[i].empty()) { return false; }
    }
    try {
        // Generation checks the length limits and prefix space, including unused archive entries.
        return core::CanonicalCodeGenerator::generate(report.header().codeLengths) == report.codes;
    } catch (const std::invalid_argument&) {
        return false;
    }
}

// Tree Explorer - canonical assignments can reorder leaves relative to the merge tree.
// Keep unused codes from an imported table so every edge matches the file.
std::vector<format::CompressionTreeNode> canonicalTree(const format::CompressionReport& report)
{
    if (!report.originalSize) { return {}; }
    std::vector<format::CompressionTreeNode> nodes{{report.originalSize, {}, {}, {}}};
    for (std::size_t symbol = 0; symbol < report.codes.size(); ++symbol) {
        if (report.codes[symbol].empty()) { continue; }
        std::size_t id = 0;
        for (const auto bit : report.codes[symbol]) {
            auto& edge = bit ? nodes[id].right : nodes[id].left;
            if (!edge) { edge = nodes.size(); }
            id = *edge;
            if (id == nodes.size()) { nodes.push_back({}); }
            nodes[id].frequency += report.frequencies[symbol];
        }
        nodes[id].symbol = static_cast<core::Byte>(symbol);
    }
    return nodes;
}

} // namespace entrelis::application
