#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

#include <iosfwd>
#include <vector>

namespace entrelis::core {

class BitWriter
{
public:
    void writeBit(bool bit);
    void writeBits(std::span<const Byte> bits);
    void alignToByte();
    std::uint64_t bitCount() const noexcept;
    std::span<const Byte> bufferedBytes() const noexcept { return bytes_; }
    // Drains whole bytes without resetting the total bit count or discarding partial bits.
    void flushCompleteBytes(std::ostream& output);
    std::vector<Byte> takeBytes() && noexcept;

private:
    std::vector<Byte> bytes_;
    std::uint64_t bitCount_ = 0;
};

} // namespace entrelis::core
