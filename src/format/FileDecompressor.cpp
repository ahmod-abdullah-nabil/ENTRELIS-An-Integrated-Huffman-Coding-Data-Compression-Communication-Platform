#include "FileDecompressor.hpp"

#include "Crc32.hpp"
#include "CompressionReport.hpp"
#include "FileIo.hpp"
#include "HufDeserializer.hpp"
#include "core/coding/HuffmanDecoder.hpp"

#include <stdexcept>
#include <algorithm>

namespace entrelis::format {

namespace {

HufFileHeader readHeader(std::ifstream& input, std::uint64_t maxOutputBytes)
{
    input.seekg(0, std::ios::end);
    const auto size = static_cast<std::streamoff>(input.tellg());
    if (size < 0 || !input.seekg(0)) {
        throw std::ios_base::failure("Cannot determine .huf input size");
    }
    HufHeaderBytes bytes;
    const auto extend = [&](std::size_t end) {
        const auto start = bytes.size();
        bytes.resize(end);
        input.read(reinterpret_cast<char*>(bytes.data() + start), static_cast<std::streamsize>(end - start));
        if (input.bad() || (input.fail() && !input.eof())) {
            throw std::ios_base::failure("Cannot read .huf header");
        }
        bytes.resize(start + static_cast<std::size_t>(input.gcount()));
    };
    // Read the size probe first, then only the rest of the header, leaving the stream at the payload.
    extend(HufDeserializer::probeSize);
    extend(HufDeserializer::headerSize(bytes));
    return HufDeserializer::deserialize(bytes, static_cast<std::uintmax_t>(size), maxOutputBytes);
}

} // namespace

HufFileHeader FileDecompressor::inspect(const std::filesystem::path& source, std::uint64_t maxOutputBytes) const
{
    auto input = detail::openInput(source);
    return readHeader(input, maxOutputBytes);
}

// Decompression backend - decode to staged output and publish only after CRC32 matches.
// readHeader uses HufDeserializer::deserialize; HuffmanDecodeStream rebuilds the decoding tree
// from the declared code lengths and emits restored bytes through consume.
HufFileHeader FileDecompressor::decompress(const std::filesystem::path& source, const std::filesystem::path& destination,
    std::uint64_t maxOutputBytes, std::vector<core::Byte>* payloadPreview, core::FrequencyTable* frequencies) const
{
    auto input = detail::openInput(source);
    const auto header = readHeader(input, maxOutputBytes);

    detail::StagedOutput output(destination);
    core::HuffmanDecodeStream decoder(header.codeLengths, header.payloadBits, header.originalSize);
    detail::Buffer encoded;
    detail::Buffer decoded;
    std::size_t used = 0;
    core::FrequencyTable counts{};
    Crc32 crc;
    const auto flush = [&] {
        const auto chunk = std::span(decoded).first(used);
        crc.update(chunk);
        detail::writeBytes(output.stream(), chunk);
        used = 0;
    };
    const std::function<void(core::Byte)> emitByte = [&](core::Byte byte) {
        if (frequencies) { ++counts[byte]; }
        decoded[used++] = byte;
        if (used == decoded.size()) {
            flush();
        }
    };
    std::vector<core::Byte> preview;
    while (!input.eof()) {
        const auto chunk = detail::readChunk(input, encoded);
        if (payloadPreview && preview.empty()) {
            const auto prefix = chunk.first(std::min(chunk.size(), CompressionReport::previewLimit));
            preview.assign(prefix.begin(), prefix.end());
        }
        decoder.consume(chunk, emitByte);
    }
    decoder.finish();
    flush();
    // CRC32 verification - reject mismatched restored bytes before publishing the file.
    if (crc.value() != header.crc32) {
        throw std::invalid_argument(".huf CRC32 mismatch");
    }
    output.publish();
    if (payloadPreview) { *payloadPreview = std::move(preview); }
    if (frequencies) { *frequencies = counts; }
    return header;
}

} // namespace entrelis::format
