#pragma once

#include "HufFileHeader.hpp"

#include <limits>

namespace entrelis::format {

class HufDeserializer
{
public:
    // Bytes needed to call headerSize(). Every valid archive is longer.
    static constexpr std::size_t probeSize = HufFileHeader::sharedSize + 2;

    // Checks the signature and version, then returns the size of the complete header.
    static std::size_t headerSize(std::span<const core::Byte> probe);
    static HufFileHeader deserialize(std::span<const core::Byte> headerBytes, std::uintmax_t fileSize,
        std::uint64_t maxOutputBytes = std::numeric_limits<std::uint64_t>::max());
};

} // namespace entrelis::format
