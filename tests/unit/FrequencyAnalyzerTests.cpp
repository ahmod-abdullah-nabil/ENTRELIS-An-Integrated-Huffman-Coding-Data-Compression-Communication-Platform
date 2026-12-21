#include "core/analysis/FrequencyAnalyzer.hpp"
#include <gtest/gtest.h>

using namespace entrelis::core;

TEST(FrequencyAnalyzer, CountsEveryByteIncludingZero)
{
    std::vector<Byte> input;
    for (unsigned i = 0; i < 256; ++i) {
        input.push_back(static_cast<Byte>(i));
    }
    input.push_back(0);
    auto expected = FrequencyTable{};
    expected.fill(1);
    expected[0] = 2;
    EXPECT_EQ(FrequencyAnalyzer::analyze(input), expected);
    EXPECT_EQ(FrequencyAnalyzer::analyze({}), FrequencyTable{});
}
