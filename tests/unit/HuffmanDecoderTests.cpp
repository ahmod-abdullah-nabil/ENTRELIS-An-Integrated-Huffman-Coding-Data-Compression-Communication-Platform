#include "core/coding/HuffmanDecoder.hpp"
#include "core/coding/HuffmanEncoder.hpp"
#include <gtest/gtest.h>

#include <random>

using namespace entrelis::core;

namespace {

std::vector<Byte> decode(const EncodedData& data)
{
    return HuffmanDecoder::decode(data.payload, data.codeLengths, data.payloadBits, data.originalSize);
}

} // namespace

TEST(HuffmanDecoder, RoundTripsEmptySingletonTextAndUtf8)
{
    const std::vector<std::vector<Byte>> inputs{
        {}, {0}, std::vector<Byte>(513, 255),
        {'H', 'u', 'f', 'f', 'm', 'a', 'n', ' ', 'c', 'o', 'd', 'i', 'n', 'g'},
        {0x41, 0x00, 0xc3, 0xa9, 0xf0, 0x9f, 0x8c, 0x8d, 0x00},
    };
    for (const auto& input : inputs) {
        EXPECT_EQ(decode(HuffmanEncoder::encode(input)), input);
    }
}

TEST(HuffmanDecoder, RoundTripsAllBytesAndSeededLargeBuffers)
{
    std::vector<Byte> allBytes;
    for (unsigned byte = 0; byte < 256; ++byte) {
        allBytes.push_back(static_cast<Byte>(byte));
    }
    const auto encoded = HuffmanEncoder::encode(allBytes);
    EXPECT_EQ(encoded.payload, allBytes);
    EXPECT_EQ(decode(encoded), allBytes);

    std::mt19937 generator(0x4a31u);
    for (const auto size : {2u, 19u, 4096u, 1u << 20}) {
        std::vector<Byte> input(size);
        for (auto& byte : input) {
            byte = static_cast<Byte>(generator() % (size == 4096 ? 3 : 256));
        }
        EXPECT_EQ(decode(HuffmanEncoder::encode(input)), input) << "Size: " << size;
    }
}

TEST(HuffmanDecoder, DecodesA255BitCodeword)
{
    CodeLengths lengths{};
    for (unsigned i = 0; i < 255; ++i) {
        lengths[i] = static_cast<std::uint16_t>(i + 1);
    }
    lengths[255] = 255;
    std::vector<Byte> payload(32, 0xff);
    payload.back() = 0xfe;
    EXPECT_EQ(HuffmanDecoder::decode(payload, lengths, 255, 1), (std::vector<Byte>{255}));
    EXPECT_THROW(HuffmanDecoder::decode(payload, lengths, 256, 1), std::invalid_argument);
}

TEST(HuffmanDecoder, RoundTripsHighlySkewedFrequencies)
{
    std::vector<Byte> input(65'536, 0);
    for (Byte symbol = 1; symbol <= 24; ++symbol) {
        input.push_back(symbol);
    }
    const auto encoded = HuffmanEncoder::encode(input);
    EXPECT_EQ(encoded.codeLengths[0], 1);
    EXPECT_EQ(decode(encoded), input);
}

TEST(HuffmanDecoder, RejectsPayloadSizePaddingAndOutputLengthMismatches)
{
    auto data = HuffmanEncoder::encode(std::vector<Byte>(9, 42));
    auto malformed = data;
    malformed.payload.pop_back();
    EXPECT_THROW(decode(malformed), std::invalid_argument);
    malformed = data;
    malformed.payload.push_back(0);
    EXPECT_THROW(decode(malformed), std::invalid_argument);
    malformed = data;
    malformed.payload.back() = 1;
    EXPECT_THROW(decode(malformed), std::invalid_argument);
    malformed = data;
    malformed.originalSize = 8;
    EXPECT_THROW(decode(malformed), std::invalid_argument);
    malformed.originalSize = UINT64_MAX;
    EXPECT_THROW(decode(malformed), std::invalid_argument);
    EXPECT_THROW(HuffmanDecoder::decode(data.payload, data.codeLengths, 9, 9, 8), std::length_error);
}

TEST(HuffmanDecoder, RejectsInvalidTablesMissingBranchesAndPartialCodewords)
{
    auto data = HuffmanEncoder::encode(std::vector<Byte>{42});
    data.payload[0] = 0x80;
    EXPECT_THROW(decode(data), std::invalid_argument);
    data.codeLengths[42] = 2;
    EXPECT_THROW(decode(data), std::invalid_argument);
    CodeLengths lengths{};
    lengths[5] = 1;
    lengths[6] = lengths[7] = 2;
    EXPECT_THROW(HuffmanDecoder::decode(std::array<Byte, 1>{0x80}, lengths, 1, 1), std::invalid_argument);
    EXPECT_THROW(HuffmanDecoder::decode(std::array<Byte, 1>{0x00}, lengths, 3, 2), std::invalid_argument);
    EXPECT_THROW(HuffmanDecoder::decode(std::array<Byte, 1>{0xa0}, lengths, 3, 2), std::invalid_argument);
    EXPECT_THROW(HuffmanDecoder::decode({}, lengths, 0, 0), std::invalid_argument);
}
