#include "HuffmanDecoder.hpp"

#include "core/bitstream/BitReader.hpp"
#include "CanonicalCodeGenerator.hpp"

#include <algorithm>
#include <stdexcept>

namespace entrelis::core {

// Rebuild the decoding tree - derive the branches from the canonical code lengths.
HuffmanDecodeStream::HuffmanDecodeStream(const CodeLengths& lengths, std::uint64_t payloadBits,
    std::uint64_t originalSize)
    : trie_(1), remainingBits_(payloadBits), remainingOutput_(originalSize)
{
    const auto codes = HuffmanDecoder::validateMetadata(lengths, payloadBits, originalSize);
    for (std::size_t symbol = 0; symbol < codes.size(); ++symbol) {
        if (codes[symbol].empty()) {
            continue;
        }
        std::size_t current = 0;
        for (const auto bit : codes[symbol]) {
            auto next = trie_[current].children[bit];
            if (next == missing) {
                next = trie_.size();
                trie_[current].children[bit] = next;
                trie_.emplace_back();
            }
            current = next;
        }
        trie_[current].symbol = symbol;
    }
}

// Decode payload - follow each bit, emit a byte at each leaf, and reject bad padding.
void HuffmanDecodeStream::consume(std::span<const Byte> bytes, const std::function<void(Byte)>& emitByte)
{
    const auto remainingBytes = bytesForBits(remainingBits_);
    if (bytes.size() > remainingBytes) {
        throw std::invalid_argument("Payload contains too many bytes");
    }
    const auto bits = bytes.size() == remainingBytes ? remainingBits_ : std::uint64_t{bytes.size()} * 8;
    if (const auto tail = bits % 8; tail != 0 && (bytes.back() & ((1u << (8 - tail)) - 1u)) != 0) {
        throw std::invalid_argument("Payload padding must be zero");
    }
    BitReader reader(bytes, bits);
    while (!reader.atEnd()) {
        if (remainingOutput_ == 0) {
            throw std::invalid_argument("Trailing bits after declared output");
        }
        const auto next = trie_[current_].children[reader.readBit()];
        if (next == missing) {
            throw std::invalid_argument("Payload contains an impossible Huffman code");
        }
        current_ = next;
        if (trie_[current_].symbol != missing) {
            emitByte(static_cast<Byte>(trie_[current_].symbol));
            --remainingOutput_;
            current_ = 0;
        }
    }
    remainingBits_ -= bits;
}

// End-of-stream check - require the declared bits and bytes to end on a code boundary.
void HuffmanDecodeStream::finish() const
{
    if (remainingBits_ != 0 || remainingOutput_ != 0 || current_ != 0) {
        throw std::invalid_argument("Payload ends before the declared output is complete");
    }
}

CanonicalCodeTable HuffmanDecoder::validateMetadata(
    const CodeLengths& lengths, std::uint64_t payloadBits, std::uint64_t originalSize)
{
    const auto longest = *std::ranges::max_element(lengths);
    if (originalSize == 0 && payloadBits == 0 && longest == 0) {
        return {};
    }
    if (originalSize == 0 || payloadBits == 0 || longest == 0) {
        throw std::invalid_argument("Inconsistent empty Huffman stream metadata");
    }

    auto codes = CanonicalCodeGenerator::generate(lengths);
    auto shortest = longest;
    for (const auto length : lengths) {
        if (length != 0) {
            shortest = std::min(shortest, length);
        }
    }
    // Divide rather than multiply by the untrusted output size.
    const auto minOutput = payloadBits / longest + (payloadBits % longest != 0);
    if (originalSize > payloadBits / shortest || originalSize < minOutput) {
        throw std::invalid_argument("Declared output size is impossible for the payload bit count");
    }
    return codes;
}

std::vector<Byte> HuffmanDecoder::decode(std::span<const Byte> payload, const CodeLengths& lengths,
    std::uint64_t payloadBits, std::uint64_t originalSize, std::uint64_t maxOutputBytes)
{
    if (bytesForBits(payloadBits) != payload.size()) {
        throw std::invalid_argument("Payload size does not match its bit count");
    }
    HuffmanDecodeStream decoder(lengths, payloadBits, originalSize);
    std::vector<Byte> output;
    if (originalSize > maxOutputBytes || originalSize > output.max_size()) {
        throw std::length_error("Declared output exceeds the decode size limit");
    }
    output.reserve(static_cast<std::size_t>(originalSize));
    decoder.consume(payload, [&output](Byte byte) { output.push_back(byte); });
    decoder.finish();
    return output;
}

} // namespace entrelis::core
