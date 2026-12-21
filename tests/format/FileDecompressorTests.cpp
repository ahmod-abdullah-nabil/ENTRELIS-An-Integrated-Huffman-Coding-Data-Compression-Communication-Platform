#include "FileTestSupport.hpp"
#include "format/FileDecompressor.hpp"

using namespace entrelis::format;

using FileDecompressorTest = FileTest;

namespace {

// A standalone v1 fixture: one 'A' (CRC32 0xd3d99e8b), encoded as bit 0.
std::vector<entrelis::core::Byte> singletonArchive()
{
    std::vector<entrelis::core::Byte> bytes(285);
    bytes[0] = 0x45;
    bytes[1] = 0x4e;
    bytes[2] = 0x54;
    bytes[3] = 0x52;
    bytes[4] = bytes[8] = bytes[16] = bytes[93] = 1;
    bytes[24] = 0x8b;
    bytes[25] = 0x9e;
    bytes[26] = 0xd9;
    bytes[27] = 0xd3;
    return bytes;
}

} // namespace

TEST_F(FileDecompressorTest, ReadsIndependentFixtureAndPreservesExistingFiles)
{
    const auto archive = directory / "in.huf";
    const auto output = directory / "out";
    const auto bytes = singletonArchive();
    write(archive, bytes);
    const FileDecompressor service;
    EXPECT_THROW(service.decompress(archive, archive), std::filesystem::filesystem_error);
    EXPECT_THROW(service.decompress(archive, directory / "missing" / "out"), std::filesystem::filesystem_error);
    EXPECT_THROW(service.decompress(archive, output, 0), std::length_error);
    EXPECT_FALSE(std::filesystem::exists(output));
    service.decompress(archive, output, 1);
    EXPECT_EQ(read(output), (std::vector<Byte>{'A'}));
    EXPECT_THROW(service.decompress(archive, output), std::filesystem::filesystem_error);
    EXPECT_EQ(read(output), (std::vector<Byte>{'A'}));
    EXPECT_EQ(read(archive), bytes);
}

TEST_F(FileDecompressorTest, RejectsCorruptionAndLeavesNoTemporaryOutput)
{
    const auto archive = directory / "in.huf";
    const auto output = directory / "out";
    const auto check = [&](const std::vector<Byte>& bytes) {
        write(archive, bytes);
        EXPECT_THROW(FileDecompressor{}.decompress(archive, output), std::invalid_argument);
        EXPECT_FALSE(std::filesystem::exists(output));
        EXPECT_EQ(std::distance(std::filesystem::directory_iterator(directory),
                      std::filesystem::directory_iterator{}), 1);
    };
    for (const auto offset : {0, 4, 6, 16, 24, 93, 284}) {
        SCOPED_TRACE(offset);
        auto bytes = singletonArchive();
        bytes[offset] ^= 1;
        check(bytes);
    }

    auto bytes = singletonArchive();
    bytes.back() = 0x80;
    check(bytes);
    bytes.push_back(0);
    check(bytes);
    bytes.resize(284);
    check(bytes);
    bytes.resize(283);
    check(bytes);
}

TEST_F(FileDecompressorTest, DecodesCodewordSpanningTwoFileChunks)
{
    // Canonical codes: A=0, B=10, C=11. B begins on the last bit of the first chunk.
    constexpr std::size_t chunk = 65'536;
    auto bytes = singletonArchive();
    bytes.resize(284 + chunk + 1);
    bytes[8] = 0;
    bytes[10] = 8;
    bytes[18] = 8;
    bytes[94] = bytes[95] = 2;
    bytes[284 + chunk - 1] = 1;
    std::vector<Byte> expected(chunk * 8, 'A');
    expected.back() = 'B';
    // CRC32 of 524287 ASCII 'A' bytes followed by 'B'.
    bytes[24] = 0x72;
    bytes[25] = 0x4b;
    bytes[26] = 0xd6;
    bytes[27] = 0x8d;
    const auto source = directory / "in.huf";
    const auto output = directory / "out";
    write(source, bytes);
    entrelis::core::FrequencyTable counts{};
    FileDecompressor{}.decompress(source, output, expected.size(), nullptr, &counts);
    EXPECT_EQ(counts['A'], expected.size() - 1);
    EXPECT_EQ(counts['B'], 1u);
    EXPECT_EQ(counts['C'], 0u);
    EXPECT_EQ(read(output), expected);
    std::filesystem::remove(output);
    bytes[24] ^= 1;
    write(source, bytes);
    counts.fill(99);
    EXPECT_THROW(FileDecompressor{}.decompress(source, output, expected.size(), nullptr, &counts), std::invalid_argument);
    EXPECT_EQ(counts['A'], 99u);
    EXPECT_FALSE(std::filesystem::exists(output));
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(directory), std::filesystem::directory_iterator{}), 1);
}
