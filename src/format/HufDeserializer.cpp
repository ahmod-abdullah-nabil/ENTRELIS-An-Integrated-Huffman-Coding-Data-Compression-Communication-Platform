#include "HufDeserializer.hpp"

#include "core/bitstream/BitReader.hpp"

#include <algorithm>
#include <functional>
#include <stdexcept>

namespace entrelis::format {
namespace {

template<typename Integer>
Integer readLittleEndian(std::span<const core::Byte> bytes, std::size_t offset)
{
    std::uint64_t result = 0;
    for (std::size_t i = 0; i < sizeof(Integer); ++i) {
        result |= std::uint64_t{bytes[offset + i]} << (i * 8);
    }
    return static_cast<Integer>(result);
}

// Reads the variable part of a version 2 header. Only the serializer's own encoding is accepted,
// so each header has exactly one valid representation.
class TableReader
{
public:
    explicit TableReader(std::span<const core::Byte> bytes) : bytes_(bytes) {}

    std::span<const core::Byte> take(std::size_t count)
    {
        if (count > bytes_.size()) { throw std::invalid_argument("Truncated .huf header field"); }
        const auto result = bytes_.first(count);
        bytes_ = bytes_.subspan(count);
        return result;
    }

    std::size_t varint()
    {
        std::size_t value = 0;
        for (unsigned shift = 0; shift < 21; shift += 7) {
            const auto byte = take(1).front();
            value |= std::size_t{byte & 0x7fu} << shift;
            if ((byte & 0x80u) == 0) {
                if (byte == 0 && shift != 0) { break; }
                return value;
            }
        }
        throw std::invalid_argument("Invalid .huf header integer");
    }

    core::CodeLengths codeLengths()
    {
        std::vector<std::size_t> counts(take(1).front());
        for (auto& count : counts) { count = varint(); }
        if (!counts.empty() && counts.back() == 0) {
            throw std::invalid_argument("Unused maximum length in .huf code table");
        }
        core::CodeLengths lengths{};
        for (std::size_t i = 0; i < counts.size(); ++i) {
            const auto symbols = take(counts[i]);
            if (std::ranges::adjacent_find(symbols, std::greater_equal{}) != symbols.end()) {
                throw std::invalid_argument("Unordered symbols in .huf code table");
            }
            for (const auto symbol : symbols) {
                if (lengths[symbol] != 0) { throw std::invalid_argument("Repeated symbol in .huf code table"); }
                lengths[symbol] = static_cast<std::uint16_t>(i + 1);
            }
        }
        return lengths;
    }

    bool atEnd() const noexcept { return bytes_.empty(); }

private:
    std::span<const core::Byte> bytes_;
};

} // namespace

std::size_t HufDeserializer::headerSize(std::span<const core::Byte> probe)
{
    if (probe.size() < probeSize) {
        throw std::invalid_argument("Incomplete .huf header");
    }
    if (!std::ranges::equal(probe.first(4), HufFileHeader::magic)) {
        throw std::invalid_argument("Invalid .huf magic");
    }
    switch (readLittleEndian<std::uint16_t>(probe, 4)) {
    case HufFileHeader::legacyVersion:
        return HufFileHeader::legacySize;
    case HufFileHeader::currentVersion:
        return std::max<std::size_t>(HufFileHeader::minimumSize, readLittleEndian<std::uint16_t>(probe, HufFileHeader::sharedSize));
    default:
        throw std::invalid_argument("Unsupported .huf version");
    }
}

// HUF header read - parse metadata and check it against the archive size and output limit.
HufFileHeader HufDeserializer::deserialize(std::span<const core::Byte> bytes, std::uintmax_t fileSize,
    std::uint64_t maxOutputBytes)
{
    if (bytes.size() != headerSize(bytes) || fileSize < bytes.size()) {
        throw std::invalid_argument("Incomplete or oversized .huf header");
    }
    HufFileHeader header;
    header.version = readLittleEndian<std::uint16_t>(bytes, 4);
    header.flags = readLittleEndian<std::uint16_t>(bytes, 6);
    header.originalSize = readLittleEndian<std::uint64_t>(bytes, 8);
    header.payloadBits = readLittleEndian<std::uint64_t>(bytes, 16);
    header.crc32 = readLittleEndian<std::uint32_t>(bytes, 24);
    if (header.version == HufFileHeader::legacyVersion) {
        std::ranges::copy(bytes.subspan(HufFileHeader::sharedSize), header.codeLengths.begin());
    } else {
        TableReader reader(bytes.subspan(probeSize));
        const auto name = reader.take(reader.varint());
        header.originalName.assign(name.begin(), name.end());
        header.codeLengths = reader.codeLengths();
        if (!reader.atEnd() || header.size() != readLittleEndian<std::uint16_t>(bytes, HufFileHeader::sharedSize)) {
            throw std::invalid_argument(".huf header size does not match its contents");
        }
    }
    header.validate();
    if (fileSize - bytes.size() != core::bytesForBits(header.payloadBits)) {
        throw std::invalid_argument(".huf file size does not match payload bit count");
    }
    if (header.originalSize > maxOutputBytes) {
        throw std::length_error("Declared output exceeds the .huf decode size limit");
    }
    return header;
}

} // namespace entrelis::format
