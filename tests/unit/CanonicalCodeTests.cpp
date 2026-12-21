#include "core/coding/CanonicalCodeGenerator.hpp"
#include <gtest/gtest.h>

using namespace entrelis::core;

TEST(CanonicalCodes, OrdersByLengthThenByte)
{
    CodeLengths lengths{};
    lengths[0] = lengths[255] = 2;
    lengths[8] = 1;
    const auto codes = CanonicalCodeGenerator::generate(lengths);
    EXPECT_EQ(codes[8], (CanonicalCode{0}));
    EXPECT_EQ(codes[0], (CanonicalCode{1, 0}));
    EXPECT_EQ(codes[255], (CanonicalCode{1, 1}));
}

TEST(CanonicalCodes, GeneratesMaximumLengthWithoutIntegerTruncation)
{
    CodeLengths lengths{};
    for (unsigned i = 0; i < 255; ++i) {
        lengths[i] = static_cast<std::uint16_t>(i + 1);
    }
    lengths[255] = 255;
    const auto codes = CanonicalCodeGenerator::generate(lengths);
    EXPECT_EQ(codes[255], CanonicalCode(255, 1));
    auto penultimate = CanonicalCode(255, 1);
    penultimate.back() = 0;
    EXPECT_EQ(codes[254], penultimate);
}

TEST(CanonicalCodes, RejectsNonHuffmanTables)
{
    CodeLengths lengths{};
    lengths[0] = 256;
    EXPECT_THROW(CanonicalCodeGenerator::generate(lengths), std::invalid_argument);
    lengths[0] = 2;
    EXPECT_THROW(CanonicalCodeGenerator::generate(lengths), std::invalid_argument);
    lengths[1] = 2;
    EXPECT_THROW(CanonicalCodeGenerator::generate(lengths), std::invalid_argument);
    lengths[0] = lengths[1] = lengths[2] = 1;
    EXPECT_THROW(CanonicalCodeGenerator::generate(lengths), std::invalid_argument);
}
