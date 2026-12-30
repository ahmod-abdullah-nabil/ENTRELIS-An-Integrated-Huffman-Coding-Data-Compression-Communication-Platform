#include "HufSerializer.hpp"

#include <algorithm>

namespace entrelis::format {
namespace {

template<typename Integer>
void appendLittleEndian(HufHeaderBytes& bytes, Integer value)
{
    for (std::size_t i = 0; i < sizeof(Integer); ++i) {
        bytes.push_back(static_cast<core::Byte>(value >> (i * 8)));
    }
}

void appendVarint(HufHeaderBytes& bytes, std::size_t value)
{
    while (value >= 0x80) {
        bytes.push_back(static_cast<core::Byte>(value | 0x80));
        value >>= 7;
    }
    bytes.push_back(static_cast<core::Byte>(value));
}

// Canonical codes follow from the number of codes of each length and the symbols in code order.
void appendTable(HufHeaderBytes& bytes, const core::CodeLengths& lengths)
{
    const std::size_t longest = *std::ranges::max_element(lengths);
    bytes.push_back(static_cast<core::Byte>(longest));
    for (std::size_t length = 1; length <= longest; ++length) {
        appendVarint(bytes, static_cast<std::size_t>(std::ranges::count(lengths, length)));
    }
    for (std::size_t length = 1; length <= longest; ++length) {
        for (std::size_t symbol = 0; symbol < lengths.size(); ++symbol) {
            if (lengths[symbol] == length) { bytes.push_back(static_cast<core::Byte>(symbol)); }
        }
    }
}

} // namespace

// HUF header write - store the metadata needed to decode and verify the payload.
HufHeaderBytes HufSerializer::serialize(const HufFileHeader& header)
{
    header.validate();
    HufHeaderBytes bytes(HufFileHeader::magic.begin(), HufFileHeader::magic.end());
    bytes.reserve(header.size());
    appendLittleEndian(bytes, header.version);
    appendLittleEndian(bytes, header.flags);
    appendLittleEndian(bytes, header.originalSize);
    appendLittleEndian(bytes, header.payloadBits);
    appendLittleEndian(bytes, header.crc32);
    if (header.version == HufFileHeader::legacyVersion) {
        for (const auto length : header.codeLengths) { bytes.push_back(static_cast<core::Byte>(length)); }
        return bytes;
    }
    appendLittleEndian(bytes, static_cast<std::uint16_t>(header.size()));
    appendVarint(bytes, header.originalName.size());
    bytes.insert(bytes.end(), header.originalName.begin(), header.originalName.end());
    appendTable(bytes, header.codeLengths);
    return bytes;
}

} // namespace entrelis::format
