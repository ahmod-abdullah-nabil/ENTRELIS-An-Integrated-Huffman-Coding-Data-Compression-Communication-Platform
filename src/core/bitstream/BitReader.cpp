#include "BitReader.hpp"

#include <stdexcept>

namespace entrelis::core {

BitReader::BitReader(std::span<const Byte> bytes, std::uint64_t bitCount)
    : bytes_(bytes), bitCount_(bitCount)
{
    if (bytesForBits(bitCount_) > bytes_.size()) {
        throw std::invalid_argument("Bit count exceeds available bytes");
    }
}

// Read packed bits - extract the next digit from the most significant end first.
bool BitReader::readBit()
{
    if (atEnd()) {
        throw std::out_of_range("Cannot read past end of bitstream");
    }
    const auto byte = bytes_[static_cast<std::size_t>(position_ / 8)];
    const auto shift = 7 - position_ % 8;
    ++position_;
    return ((byte >> shift) & 1u) != 0;
}

void BitReader::readBits(std::span<Byte> output)
{
    if (output.size() > bitCount_ - position_) {
        throw std::out_of_range("Cannot read past end of bitstream");
    }
    for (auto& bit : output) {
        bit = static_cast<Byte>(readBit());
    }
}

bool BitReader::atEnd() const noexcept
{
    return position_ == bitCount_;
}

} // namespace entrelis::core
