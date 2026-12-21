#include "core/coding/HuffmanEncoder.hpp"
#include <gtest/gtest.h>

using namespace entrelis::core;

TEST(HuffmanEncoder, EmitsEmptyMetadataForEmptyInput)
{
    const auto encoded = HuffmanEncoder::encode({});
    EXPECT_TRUE(encoded.payload.empty());
    EXPECT_EQ(encoded.originalSize, 0u);
    EXPECT_EQ(encoded.payloadBits, 0u);
    EXPECT_EQ(encoded.codeLengths, CodeLengths{});
}

TEST(HuffmanEncoder, UsesOneZeroBitPerSingletonSymbol)
{
    for (const auto size : {1u, 9u}) {
        const auto encoded = HuffmanEncoder::encode(std::vector<Byte>(size, 255));
        EXPECT_EQ(encoded.originalSize, size);
        EXPECT_EQ(encoded.payloadBits, size);
        auto lengths = CodeLengths{};
        lengths[255] = 1;
        EXPECT_EQ(encoded.codeLengths, lengths);
        EXPECT_EQ(encoded.payload, std::vector<Byte>((size + 7) / 8, 0));
    }
}

TEST(HuffmanEncoder, PacksKnownCanonicalCodesInInputOrder)
{
    const std::vector<Byte> input{3, 2, 1, 0, 3, 2};
    const auto encoded = HuffmanEncoder::encode(input);
    EXPECT_EQ(encoded.payloadBits, 12u);
    EXPECT_EQ(encoded.payload, (std::vector<Byte>{0x5f, 0x20}));
}
