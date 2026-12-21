#pragma once

#include "core/coding/CanonicalCode.hpp"

#include <string>

namespace entrelis::format {

struct HufFileHeader
{
    // Both versions share the first 28 bytes. Version 1 then stores 256 fixed code lengths.
    // Version 2 stores its own size, the source name, and a table with only the symbols in use.
    static constexpr std::size_t sharedSize = 28;
    static constexpr std::size_t legacySize = 284;
    static constexpr std::size_t minimumSize = 32;
    static constexpr std::uint16_t legacyVersion = 1;
    static constexpr std::uint16_t currentVersion = 2;
    static constexpr std::uint16_t messageFlag = 1;
    static constexpr std::array<core::Byte, 4> magic{0x45, 0x4e, 0x54, 0x52};

    std::uint16_t version = currentVersion;
    std::uint16_t flags = 0;
    std::uint64_t originalSize = 0;
    std::uint64_t payloadBits = 0;
    std::uint32_t crc32 = 0;
    core::CodeLengths codeLengths{};
    std::string originalName;

    std::size_t size() const noexcept;
    bool isMessage() const noexcept { return (flags & messageFlag) != 0; }
    void validate() const;
    bool operator==(const HufFileHeader&) const = default;
};

using HufHeaderBytes = std::vector<core::Byte>;

// Little-endian base-128 integers: seven bits per byte, with the high bit set on all but the last.
constexpr std::size_t varintSize(std::size_t value) noexcept
{
    std::size_t size = 1;
    while (value >= 0x80) {
        value >>= 7;
        ++size;
    }
    return size;
}

} // namespace entrelis::format
