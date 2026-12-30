#include "HuffmanEncoder.hpp"

#include "core/bitstream/BitWriter.hpp"
#include "core/tree/HuffmanTreeBuilder.hpp"
#include "CanonicalCodeGenerator.hpp"

#include <utility>

namespace entrelis::core {

// In-memory Huffman encoder - count, build, assign, and pack a buffer without file I/O.
EncodedData HuffmanEncoder::encode(std::span<const Byte> input)
{
    const auto frequencies = FrequencyAnalyzer::analyze(input);
    const auto lengths = HuffmanTreeBuilder::build(frequencies).codeLengths();
    const auto codes = CanonicalCodeGenerator::generate(lengths);

    BitWriter writer;
    for (const auto symbol : input) {
        writer.writeBits(codes[symbol]);
    }
    const auto payloadBits = writer.bitCount();
    return {std::move(writer).takeBytes(), lengths, payloadBits, input.size()};
}

} // namespace entrelis::core
