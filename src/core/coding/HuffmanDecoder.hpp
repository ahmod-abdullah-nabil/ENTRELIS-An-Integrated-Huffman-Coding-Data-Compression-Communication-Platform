#pragma once

#include "CanonicalCode.hpp"

#include <functional>
#include <limits>

namespace entrelis::core {

class HuffmanDecodeStream
{
public:
    HuffmanDecodeStream(const CodeLengths& lengths, std::uint64_t payloadBits, std::uint64_t originalSize);

    // Feed consecutive bytes and call finish() at EOF. Discard the decoder after an exception.
    void consume(std::span<const Byte> bytes, const std::function<void(Byte)>& emitByte);
    void finish() const;

private:
    static constexpr auto missing = std::numeric_limits<std::size_t>::max();
    struct Node
    {
        std::array<std::size_t, 2> children{missing, missing};
        std::size_t symbol = missing;
    };

    std::vector<Node> trie_;
    std::uint64_t remainingBits_;
    std::uint64_t remainingOutput_;
    std::size_t current_ = 0;
};

class HuffmanDecoder
{
public:
    static CanonicalCodeTable validateMetadata(
        const CodeLengths& lengths, std::uint64_t payloadBits, std::uint64_t originalSize);
    static std::vector<Byte> decode(
        std::span<const Byte> payload, const CodeLengths& lengths, std::uint64_t payloadBits,
        std::uint64_t originalSize, std::uint64_t maxOutputBytes = std::numeric_limits<std::uint64_t>::max());
};

} // namespace entrelis::core
