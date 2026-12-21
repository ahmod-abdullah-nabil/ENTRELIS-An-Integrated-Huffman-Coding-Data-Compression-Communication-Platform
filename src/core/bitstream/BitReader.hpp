#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

namespace entrelis::core {

constexpr std::uint64_t bytesForBits(std::uint64_t bits) noexcept
{
    return bits / 8 + (bits % 8 != 0);
}

class BitReader
{
public:
    BitReader(std::span<const Byte> bytes, std::uint64_t bitCount);
    bool readBit();
    void readBits(std::span<Byte> output);
    bool atEnd() const noexcept;

private:
    std::span<const Byte> bytes_;
    std::uint64_t bitCount_;
    std::uint64_t position_ = 0;
};

} // namespace entrelis::core
