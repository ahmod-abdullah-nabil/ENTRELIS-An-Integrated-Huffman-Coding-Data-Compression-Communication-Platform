#include "core/tree/HuffmanTreeBuilder.hpp"
#include <gtest/gtest.h>

using namespace entrelis::core;

TEST(HuffmanTreeBuilder, BreaksLeafAndSubtreeTiesByMinimumSymbol)
{
    FrequencyTable frequencies{};
    frequencies[0] = frequencies[1] = 1;
    frequencies[2] = frequencies[3] = 2;
    CodeLengths expected{};
    expected[0] = expected[1] = 3;
    expected[2] = 2;
    expected[3] = 1;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto tree = HuffmanTreeBuilder::build(frequencies);
        ASSERT_NE(tree.root(), nullptr);
        EXPECT_EQ(tree.root()->frequency, 6u);
        EXPECT_EQ(tree.codeLengths(), expected);
    }
}

TEST(HuffmanTreeBuilder, HandlesEmptyAndSingletonTrees)
{
    FrequencyTable frequencies{};
    EXPECT_EQ(HuffmanTreeBuilder::build(frequencies).root(), nullptr);
    frequencies[255] = 42;
    EXPECT_EQ(HuffmanTreeBuilder::build(frequencies).codeLengths()[255], 1u);
}

TEST(HuffmanTreeBuilder, HandlesSkewAndRejectsFrequencyOverflow)
{
    FrequencyTable frequencies{};
    frequencies[0] = frequencies[1] = 1;
    for (unsigned i = 2; i < 70; ++i) {
        frequencies[i] = frequencies[i - 1] + frequencies[i - 2];
    }
    EXPECT_EQ(HuffmanTreeBuilder::build(frequencies).codeLengths()[0], 69u);
    frequencies[0] = UINT64_MAX;
    EXPECT_THROW(HuffmanTreeBuilder::build(frequencies), std::overflow_error);
}
