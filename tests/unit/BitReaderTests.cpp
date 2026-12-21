#include "core/bitstream/BitReader.hpp"
#include <gtest/gtest.h>
#include <array>

using namespace entrelis::core;

TEST(BitReader, ReadsAcrossBytesWithoutConsumingPadding)
{
    const std::array<Byte, 2> bytes{0xa1, 0x80};
    BitReader reader(bytes, 9);
    EXPECT_TRUE(reader.readBit());
    std::array<Byte, 8> bits{};
    reader.readBits(bits);
    EXPECT_EQ(bits, (std::array<Byte, 8>{0, 1, 0, 0, 0, 0, 1, 1}));
    EXPECT_TRUE(reader.atEnd());
    EXPECT_THROW(reader.readBit(), std::out_of_range);
}

TEST(BitReader, RejectsTruncationBeforeChangingPosition)
{
    const std::array<Byte, 1> bytes{0x80};
    EXPECT_THROW(BitReader(bytes, 9), std::invalid_argument);
    EXPECT_THROW(BitReader(bytes, UINT64_MAX), std::invalid_argument);
    BitReader reader(bytes, 1);
    std::array<Byte, 2> output{};
    EXPECT_THROW(reader.readBits(output), std::out_of_range);
    EXPECT_TRUE(reader.readBit());
}
