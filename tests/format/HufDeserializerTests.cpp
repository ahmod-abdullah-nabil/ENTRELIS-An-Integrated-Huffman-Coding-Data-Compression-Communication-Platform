#include "format/HufDeserializer.hpp"

#include <gtest/gtest.h>

using namespace entrelis::format;

TEST(HufDeserializer, RejectsMalformedLegacyFieldsAndWrongFileLengths)
{
    const std::array<entrelis::core::Byte, 284> empty{0x45, 0x4e, 0x54, 0x52, 1};
    HufFileHeader legacy;
    legacy.version = HufFileHeader::legacyVersion;
    EXPECT_EQ(HufDeserializer::deserialize(empty, 284), legacy);
    for (const auto offset : {0, 4, 6, 8, 16, 24, 28}) {
        auto bytes = empty;
        bytes[offset] ^= 1;
        EXPECT_THROW(HufDeserializer::deserialize(bytes, 284), std::invalid_argument) << offset;
    }
    EXPECT_THROW(HufDeserializer::deserialize(std::span(empty).first(283), 283), std::invalid_argument);
    auto singleton = empty;
    singleton[8] = singleton[16] = singleton[28] = 1;
    EXPECT_NO_THROW(HufDeserializer::deserialize(singleton, 285));
    EXPECT_THROW(HufDeserializer::deserialize(singleton, 284), std::invalid_argument);
    EXPECT_THROW(HufDeserializer::deserialize(singleton, 286), std::invalid_argument);
    EXPECT_THROW(HufDeserializer::deserialize(singleton, 285, 0), std::length_error);
    singleton[28] = 2;
    EXPECT_THROW(HufDeserializer::deserialize(singleton, 285), std::invalid_argument);
}

TEST(HufDeserializer, RejectsMalformedCompactHeaders)
{
    using Bytes = std::vector<entrelis::core::Byte>;
    // "AAAABBC" with the name "a.txt": A=0, B=10, C=11, ten payload bits.
    const Bytes valid{0x45, 0x4e, 0x54, 0x52, 2, 0, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 0, 0, 0,
        1, 2, 3, 4, 42, 0, 5, 'a', '.', 't', 'x', 't', 2, 1, 2, 'A', 'B', 'C'};
    ASSERT_EQ(valid.size(), 42u);
    const auto header = HufDeserializer::deserialize(valid, 44);
    EXPECT_EQ(header.originalName, "a.txt");
    EXPECT_EQ(header.codeLengths['A'], 1);
    EXPECT_EQ(header.codeLengths['C'], 2);
    EXPECT_EQ(header.size(), 42u);

    const auto rejects = [](const Bytes& bytes) {
        EXPECT_THROW(HufDeserializer::deserialize(bytes, bytes.size() + 2), std::invalid_argument);
    };
    const auto change = [&](std::size_t offset, entrelis::core::Byte value) {
        SCOPED_TRACE(offset);
        auto bytes = valid;
        bytes[offset] = value;
        rejects(bytes);
    };
    change(4, 3);        // unknown version
    change(6, 2);        // unknown flag
    change(6, 1);        // a message has no filename
    change(28, 41);      // header size too small
    change(28, 43);      // header size too large
    change(30, 6);       // name runs into the table
    change(30, 200);     // unterminated name length
    change(31, '/');     // path separator in the name
    change(36, 3);       // more lengths than counts
    change(37, 2);       // counts exceed the symbols
    change(40, 'A');     // symbol listed twice
    change(41, 'B');     // symbols out of order
    for (std::size_t size = 0; size < valid.size(); ++size) {
        SCOPED_TRACE(size);
        rejects(Bytes(valid.begin(), valid.begin() + static_cast<std::ptrdiff_t>(size)));
    }
    // The same count written in two bytes is not the canonical encoding.
    auto overlong = valid;
    overlong[37] = 0x81;
    overlong.insert(overlong.begin() + 38, 0);
    overlong[28] = 43;
    rejects(overlong);
}
