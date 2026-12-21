#include "format/Crc32.hpp"

#include <gtest/gtest.h>

using entrelis::format::Crc32;
using entrelis::core::Byte;

TEST(Crc32, MatchesReferenceVectors)
{
    Crc32 crc;
    EXPECT_EQ(crc.value(), 0u);
    const std::array<Byte, 9> bytes{'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    crc.update(bytes);
    EXPECT_EQ(crc.value(), 0xcbf43926u);
}

TEST(Crc32, PreservesStateAcrossUpdates)
{
    const std::array<Byte, 9> bytes{'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    const std::span<const Byte> data(bytes);
    Crc32 crc;
    crc.update(data.first(3));
    crc.update({});
    crc.update(data.subspan(3));
    EXPECT_EQ(crc.value(), 0xcbf43926u);
}
