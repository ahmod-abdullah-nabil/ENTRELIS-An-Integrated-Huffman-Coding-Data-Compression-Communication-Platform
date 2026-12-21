#include "HufFileHeader.hpp"

#include "ArchiveName.hpp"
#include "core/coding/HuffmanDecoder.hpp"

#include <algorithm>
#include <stdexcept>

namespace entrelis::format {

std::size_t HufFileHeader::size() const noexcept
{
    if (version == legacyVersion) { return legacySize; }
    std::array<std::size_t, core::maximumCodeLength + 1> counts{};
    std::size_t symbols = 0;
    for (const auto length : codeLengths) {
        if (length != 0 && length <= core::maximumCodeLength) {
            ++counts[length];
            ++symbols;
        }
    }
    const auto longest = std::min<std::size_t>(*std::ranges::max_element(codeLengths), core::maximumCodeLength);
    auto total = sharedSize + 2 + varintSize(originalName.size()) + originalName.size() + 1 + symbols;
    for (std::size_t length = 1; length <= longest; ++length) { total += varintSize(counts[length]); }
    return total;
}

void HufFileHeader::validate() const
{
    if (version != legacyVersion && version != currentVersion) {
        throw std::invalid_argument("Unsupported .huf version");
    }
    if (version == legacyVersion ? flags != 0 : (flags & ~messageFlag) != 0) {
        throw std::invalid_argument("Unsupported .huf flags");
    }
    if (!originalName.empty() && (version == legacyVersion || isMessage() || !isPortableName(originalName))) {
        throw std::invalid_argument("Invalid .huf original name");
    }
    if (originalSize == 0 && crc32 != 0) {
        throw std::invalid_argument("Empty .huf content must have CRC32 zero");
    }
    core::HuffmanDecoder::validateMetadata(codeLengths, payloadBits, originalSize);
}

} // namespace entrelis::format
