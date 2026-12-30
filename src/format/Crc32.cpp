#include "Crc32.hpp"

namespace entrelis::format {
namespace {

constexpr auto table = [] {
    std::array<std::uint32_t, 256> entries{};
    for (std::uint32_t i = 0; i < entries.size(); ++i) {
        auto value = i;
        for (int bit = 0; bit < 8; ++bit) {
            value = (value >> 1) ^ ((value & 1u) ? 0xedb88320u : 0u);
        }
        entries[i] = value;
    }
    return entries;
}();

} // namespace

// CRC32 integrity check - accumulate the checksum over the original or restored bytes.
void Crc32::update(std::span<const core::Byte> bytes) noexcept
{
    for (const auto byte : bytes) {
        state_ = (state_ >> 8) ^ table[(state_ ^ byte) & 0xffu];
    }
}

std::uint32_t Crc32::value() const noexcept
{
    return state_ ^ 0xffffffffu;
}

} // namespace entrelis::format
