#include "format/HufSerializer.hpp"
#include "format/HufDeserializer.hpp"

#include <gtest/gtest.h>

using namespace entrelis::format;

TEST(HufSerializer, WritesExactLegacyHeaderBytes)
{
    HufFileHeader header;
    header.version = HufFileHeader::legacyVersion;
    header.originalSize = header.payloadBits = 0x0807060504030201ULL;
    header.crc32 = 0x44332211;
    header.codeLengths[255] = 1;
    std::array<entrelis::core::Byte, 284> expected{
        0x45, 0x4e, 0x54, 0x52, 1, 0, 0, 0,
        1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3, 4, 5, 6, 7, 8, 0x11, 0x22, 0x33, 0x44,
    };
    expected[283] = 1;
    EXPECT_EQ(HufSerializer::serialize(header), HufHeaderBytes(expected.begin(), expected.end()));
    EXPECT_EQ(HufDeserializer::deserialize(expected, 284 + 0x0100e0c0a0806041ULL), header);
}

TEST(HufSerializer, WritesExactCompactHeaderBytes)
{
    HufFileHeader header;
    header.originalSize = 7;
    header.payloadBits = 10;
    header.crc32 = 0x44332211;
    header.originalName = "a.txt";
    header.codeLengths['A'] = 1;
    header.codeLengths['B'] = header.codeLengths['C'] = 2;
    const HufHeaderBytes expected{0x45, 0x4e, 0x54, 0x52, 2, 0, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 0, 0, 0,
        0x11, 0x22, 0x33, 0x44, 42, 0, 5, 'a', '.', 't', 'x', 't', 2, 1, 2, 'A', 'B', 'C'};
    EXPECT_EQ(HufSerializer::serialize(header), expected);
    EXPECT_EQ(header.size(), expected.size());
    EXPECT_EQ(HufDeserializer::deserialize(expected, 44), header);
}

TEST(HufSerializer, RoundTripsMessagesFullAlphabetsAndDeepCodes)
{
    HufFileHeader message;
    message.flags = HufFileHeader::messageFlag;
    HufFileHeader uniform;
    uniform.codeLengths.fill(8); // The count 256 needs two bytes.
    uniform.originalSize = 1;
    uniform.payloadBits = 8;
    HufFileHeader deep;
    for (std::size_t i = 0; i < 255; ++i) { deep.codeLengths[i] = static_cast<std::uint16_t>(i + 1); }
    deep.codeLengths[255] = 255;
    deep.originalSize = 1;
    deep.payloadBits = 255;
    for (const auto& [header, size, payload] : {std::tuple{message, 32u, 0u}, {uniform, 297u, 1u}, {deep, 543u, 32u}}) {
        const auto bytes = HufSerializer::serialize(header);
        EXPECT_EQ(bytes.size(), size);
        EXPECT_EQ(HufDeserializer::deserialize(bytes, bytes.size() + payload), header);
    }
}
