#pragma once

#include "CanonicalCode.hpp"

namespace entrelis::core {

struct EncodedData
{
    std::vector<Byte> payload;
    CodeLengths codeLengths{};
    std::uint64_t payloadBits = 0;
    std::uint64_t originalSize = 0;
};

class HuffmanEncoder
{
public:
    static EncodedData encode(std::span<const Byte> input);
};

} // namespace entrelis::core
