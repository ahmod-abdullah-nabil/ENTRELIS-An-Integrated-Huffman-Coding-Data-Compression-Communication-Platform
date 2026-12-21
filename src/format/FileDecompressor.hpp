#pragma once

#include <cstdint>
#include <filesystem>
#include <limits>

#include "HufFileHeader.hpp"

namespace entrelis::format {

class FileDecompressor
{
public:
    // Reads and validates only the header. The payload and CRC32 remain unchecked.
    HufFileHeader inspect(const std::filesystem::path& source,
        std::uint64_t maxOutputBytes = std::numeric_limits<std::uint64_t>::max()) const;
    HufFileHeader decompress(const std::filesystem::path& source, const std::filesystem::path& destination,
        std::uint64_t maxOutputBytes = std::numeric_limits<std::uint64_t>::max(),
        std::vector<core::Byte>* payloadPreview = nullptr, core::FrequencyTable* frequencies = nullptr) const;
};

} // namespace entrelis::format
