#include "BitWriter.hpp"

#include <algorithm>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace entrelis::core {

// Binary output - pack each bit into a byte, most significant bit first.
void BitWriter::writeBit(bool bit)
{
    if (bitCount_ == std::numeric_limits<std::uint64_t>::max()) {
        throw std::overflow_error("Bit count exceeds uint64_t");
    }
    const auto offset = static_cast<unsigned>(bitCount_ % 8);
    if (offset == 0) {
        bytes_.push_back(0);
    }
    if (bit) {
        bytes_.back() |= static_cast<Byte>(0x80u >> offset);
    }
    ++bitCount_;
}

// Bit packing - append codeword digits to binary bytes, not to a text string.
void BitWriter::writeBits(std::span<const Byte> bits)
{
    if (std::ranges::any_of(bits, [](Byte bit) { return bit > 1; })) {
        throw std::invalid_argument("Each bit must be 0 or 1");
    }
    if (bits.size() > std::numeric_limits<std::uint64_t>::max() - bitCount_) {
        throw std::overflow_error("Bit count exceeds uint64_t");
    }
    for (const auto bit : bits) {
        writeBit(bit != 0);
    }
}

void BitWriter::alignToByte()
{
    const auto padding = (8 - bitCount_ % 8) % 8;
    if (padding > std::numeric_limits<std::uint64_t>::max() - bitCount_) {
        throw std::overflow_error("Aligned bit count exceeds uint64_t");
    }
    bitCount_ += padding;
}

std::uint64_t BitWriter::bitCount() const noexcept
{
    return bitCount_;
}

std::vector<Byte> BitWriter::takeBytes() && noexcept
{
    bitCount_ = 0;
    return std::exchange(bytes_, {});
}

void BitWriter::flushCompleteBytes(std::ostream& output)
{
    // Keep any unfinished byte for the next codeword without resetting the payload bit count.
    const auto partial = bitCount_ % 8 != 0;
    const auto complete = bytes_.size() - partial;
    if (!std::in_range<std::streamsize>(complete)) {
        throw std::length_error("Bit buffer exceeds stream write limit");
    }
    if (complete == 0) {
        return;
    }
    if (!output.write(reinterpret_cast<const char*>(bytes_.data()), static_cast<std::streamsize>(complete))) {
        throw std::ios_base::failure("Cannot write complete bitstream bytes");
    }
    if (partial) {
        bytes_.front() = bytes_.back();
    }
    bytes_.resize(partial ? 1 : 0);
}

} // namespace entrelis::core
