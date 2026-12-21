#include "core/statistics/CompressionStatistics.hpp"
#include <gtest/gtest.h>

using namespace entrelis::core;

TEST(CompressionStatistics, DistinguishesRoundedPayloadBytesFromPayloadBits)
{
    const auto stats = CompressionStatistics::calculate(8, 9);
    EXPECT_EQ(stats.originalSize, 8u);
    EXPECT_EQ(stats.payloadSize, 2u);
    EXPECT_EQ(stats.payloadBits, 9u);
    EXPECT_EQ(*stats.compressionRatio, 0.25);
    EXPECT_EQ(stats.spaceSaved, 6.0);
    EXPECT_EQ(*stats.percentageReduction, 75.0);
    EXPECT_EQ(*stats.averageCodeLength, 1.125);
}

TEST(CompressionStatistics, ReportsExpansionAndUnavailableEmptyRatios)
{
    const auto expanded = CompressionStatistics::calculate(1, 9);
    EXPECT_EQ(expanded.spaceSaved, -1.0);
    EXPECT_EQ(*expanded.percentageReduction, -100.0);
    const auto empty = CompressionStatistics::calculate(0, 0);
    EXPECT_EQ(empty.payloadSize, 0u);
    EXPECT_FALSE(empty.compressionRatio);
    EXPECT_FALSE(empty.percentageReduction);
    EXPECT_FALSE(empty.averageCodeLength);
    EXPECT_EQ(CompressionStatistics::calculate(UINT64_MAX, UINT64_MAX).payloadSize, (UINT64_MAX / 8) + 1);
    EXPECT_EQ(CompressionStatistics::calculate(UINT64_MAX, (UINT64_MAX - 7)).spaceSaved,
              static_cast<long double>(UINT64_MAX - (UINT64_MAX / 8)));
}

TEST(CompressionStatistics, MeasuresEntropy)
{
    entrelis::core::FrequencyTable counts{};
    EXPECT_EQ(entrelis::core::entropy(counts), 0);
    counts['a'] = 9;
    EXPECT_EQ(entrelis::core::entropy(counts), 0);
    counts.fill(3);
    EXPECT_DOUBLE_EQ(entrelis::core::entropy(counts), 8);
    counts = {};
    counts[0] = 2;
    counts[1] = counts[255] = 1;
    EXPECT_DOUBLE_EQ(entrelis::core::entropy(counts), 1.5);
}
