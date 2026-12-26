#pragma once

#include "format/CompressionReport.hpp"
#include "core/statistics/CompressionStatistics.hpp"

namespace entrelis::application {

struct Inspection
{
    core::CompressionStatistics payload;
    double entropy{};
    std::size_t depth{};
    std::optional<double> archiveReduction;
};

Inspection inspect(const format::CompressionReport& report);
bool hasVerifiedCodebook(const format::CompressionReport& report);
std::vector<format::CompressionTreeNode> canonicalTree(const format::CompressionReport& report);

} // namespace entrelis::application
