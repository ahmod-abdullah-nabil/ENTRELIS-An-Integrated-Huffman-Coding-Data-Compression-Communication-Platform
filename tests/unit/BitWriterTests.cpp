#include "core/bitstream/BitWriter.hpp"
#include <gtest/gtest.h>
#include <array>
#include <sstream>
#include <utility>

using namespace entrelis::core;

TEST(BitWriter, PacksMostSignificantBitFirstAndAlignsWithZeros)
{
    BitWriter writer;
    writer.writeBit(true);
    writer.writeBits(std::array<Byte, 2>{0, 1});
    EXPECT_EQ(writer.bitCount(), 3u);
    writer.alignToByte();
    EXPECT_EQ(writer.bitCount(), 8u);
    writer.writeBit(true);
    EXPECT_EQ(writer.bitCount(), 9u);
    EXPECT_EQ(std::move(writer).takeBytes(), (std::vector<Byte>{0xa0, 0x80}));
}

TEST(BitWriter, RejectsInvalidBitWithoutWritingPartialInput)
{
    BitWriter writer;
    EXPECT_THROW(writer.writeBits(std::array<Byte, 2>{1, 2}), std::invalid_argument);
    EXPECT_EQ(writer.bitCount(), 0u);
}

TEST(BitWriter, FlushKeepsPartialByteAndTotalBitCount)
{
    BitWriter writer;
    std::ostringstream output;
    writer.writeBits(std::array<Byte, 9>{0, 1, 1, 0, 0, 1, 0, 1, 1});
    writer.flushCompleteBytes(output);
    EXPECT_EQ(output.str(), "e");
    writer.writeBit(true);
    EXPECT_EQ(writer.bitCount(), 10u);
    EXPECT_EQ(std::move(writer).takeBytes(), (std::vector<Byte>{0xc0}));
}
