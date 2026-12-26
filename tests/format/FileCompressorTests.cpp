#include "FileTestSupport.hpp"
#include "format/ArchiveName.hpp"
#include "format/FileCompressor.hpp"
#include "format/FileDecompressor.hpp"

using namespace entrelis::format;

using FileCompressorTest = FileTest;

TEST_F(FileCompressorTest, ReplacesOnlyTheApprovedFileAfterSuccessfulEncoding)
{
    const auto source = directory / "input.bin";
    const auto archive = directory / "output.huf";
    const auto restored = directory / "decoded.bin";
    const std::vector<Byte> bytes{0, 0xff, 0x0d, 0x0a, 0};
    write(source, bytes);
    write(archive, std::vector<Byte>{1, 2});
    const auto approved = ExistingFile::inspect(archive);
    FileCompressor compressor;
    EXPECT_THROW(compressor.compressWithReport(source, archive), std::filesystem::filesystem_error);
    EXPECT_THROW(compressor.compressWithReport(source, source, nullptr, ExistingFile::inspect(source)), std::runtime_error);
    EXPECT_THROW(compressor.compressWithReport(source, source, nullptr, approved), std::runtime_error);
    EXPECT_EQ(read(source), bytes);
    EXPECT_EQ(read(archive), (std::vector<Byte>{1, 2}));
    compressor.compressWithReport(source, archive, nullptr, approved);
    FileDecompressor{}.decompress(archive, restored);
    EXPECT_EQ(read(restored), bytes);
}

TEST_F(FileCompressorTest, RejectsChangedOrNewDestinationsDuringPublication)
{
    const auto file = directory / "output.bin";
    const std::vector<Byte> first{0, 1};
    const std::vector<Byte> changed{2, 3, 4};
    detail::StagedOutput fresh(file);
    write(file, first);
    EXPECT_THROW(fresh.publish(), std::filesystem::filesystem_error);
    EXPECT_EQ(read(file), first);
    detail::StagedOutput approved(file, ExistingFile::inspect(file));
    write(file, changed);
    EXPECT_THROW(approved.publish(), std::runtime_error);
    EXPECT_EQ(read(file), changed);
    EXPECT_THROW(ExistingFile::inspect(directory), std::runtime_error);
}

TEST_F(FileCompressorTest, PacksEnglishTextIntoExactlyTheExpectedBits)
{
    const auto source = directory / "english.txt";
    const auto archive = directory / "english.huf";
    const auto restored = directory / "restored.txt";
    const std::vector<Byte> original{'B', 'A', 'N', 'A', 'N', 'A'};
    write(source, original);
    const auto report = FileCompressor{}.compressWithReport(source, archive);
    entrelis::core::FrequencyTable expected{};
    expected['A'] = 3;
    expected['B'] = 1;
    expected['N'] = 2;
    EXPECT_EQ(report->frequencies, expected);
    ASSERT_TRUE(report->root);
    EXPECT_EQ(report->tree.at(*report->root).frequency, 6u);
    EXPECT_EQ(report->codes['A'], (std::vector<Byte>{0}));
    EXPECT_EQ(report->codes['B'], (std::vector<Byte>{1, 0}));
    EXPECT_EQ(report->codes['N'], (std::vector<Byte>{1, 1}));

    // B A N A N A -> 10 0 11 0 11 0, followed by seven padding zeros.
    const auto bytes = read(archive);
    const auto offset = report->headerSize();
    ASSERT_EQ(report->payloadBits, 9u);
    ASSERT_EQ(bytes.size(), offset + 2);
    EXPECT_EQ(bytes[offset], 0b10011011);
    EXPECT_EQ(bytes[offset + 1], 0);

    ASSERT_TRUE(std::filesystem::remove(source));
    FileDecompressor{}.decompress(archive, restored);
    EXPECT_EQ(read(restored), original);
}

TEST_F(FileCompressorTest, ReportsThePublishedPayloadAndAllSixStages)
{
    std::vector<Byte> input{0, 0, 0, 0xff, 0xff, 'A'};
    for (int i = 0; i < 16; ++i) {
        const auto copy = input;
        input.insert(input.end(), copy.begin(), copy.end());
    }
    const auto source = directory / "input";
    const auto archive = directory / "report.huf";
    write(source, input);
    using Stage = CompressionStage;
    using State = CompressionStageState;
    struct Observer final : CompressionObserver {
        std::array<std::pair<Stage, State>, 12> events{};
        std::size_t count{};
        std::filesystem::path path;
        bool publishedAtCompletion{};
        void stageChanged(Stage stage, State state) noexcept override
        {
            if (count < events.size()) {
                events[count] = {stage, state};
            }
            ++count;
            if (stage == Stage::Save && state == State::Completed) {
                std::error_code error;
                publishedAtCompletion = std::filesystem::exists(path, error);
            }
        }
    } observer;
    observer.path = archive;
    const auto report = FileCompressor{}.compressWithReport(source, archive, &observer);
    const auto bytes = read(archive);
    ASSERT_EQ(observer.count, 12u);
    const std::array stages{Stage::Load, Stage::Analyze, Stage::BuildTree, Stage::GenerateCodes, Stage::Encode, Stage::Save};
    for (std::size_t i = 0; i < stages.size(); ++i) {
        EXPECT_EQ(observer.events[2 * i], std::make_pair(stages[i], State::Running));
        EXPECT_EQ(observer.events[2 * i + 1], std::make_pair(stages[i], State::Completed));
    }
    EXPECT_TRUE(observer.publishedAtCompletion);
    EXPECT_EQ(report->originalSize, input.size());
    EXPECT_EQ(report->archiveSize(), bytes.size());
    // 28 shared bytes, header size, "input" with its length, then depth 2, counts 1 and 2, and 3 symbols.
    EXPECT_EQ(report->headerSize(), 42u);
    EXPECT_EQ(report->originalName, "input");
    EXPECT_EQ(report->payloadBits, 589824u);
    EXPECT_EQ(report->payloadSize(), 73728u);
    ASSERT_EQ(report->payloadPreview.size(), 256u);
    EXPECT_TRUE(std::equal(report->payloadPreview.begin(), report->payloadPreview.end(), bytes.begin() + 42));
    entrelis::core::FrequencyTable counts{};
    for (auto byte : input) { ++counts[byte]; }
    EXPECT_EQ(report->frequencies, counts);
    EXPECT_EQ(report->uniqueSymbols(), 3u);
    EXPECT_EQ(report->codes[0], (std::vector<Byte>{0}));
    EXPECT_EQ(report->codes['A'], (std::vector<Byte>{1, 0}));
    EXPECT_EQ(report->codes[255], (std::vector<Byte>{1, 1}));
    ASSERT_TRUE(report->root);
    ASSERT_EQ(report->tree.size(), 5u);
    const auto& root = report->tree.at(*report->root);
    EXPECT_EQ(root.frequency, input.size());
    ASSERT_TRUE(root.left && root.right);
    EXPECT_EQ(report->tree.at(*root.left).symbol, Byte{0});
    EXPECT_EQ(report->tree.at(*root.right).frequency, 196608u);
    EXPECT_GT(report->duration.count(), 0);
    EXPECT_EQ(report->outputPath, archive);
}

TEST_F(FileCompressorTest, PublicationRaceFailsSaveAndPreservesExistingOutput)
{
    using Stage = CompressionStage;
    using State = CompressionStageState;
    const auto source = directory / "input";
    const auto archive = directory / "race.huf";
    write(source, std::array{Byte{42}});
    struct Observer final : CompressionObserver {
        std::filesystem::path path;
        bool failed{};
        bool completed{};
        void stageChanged(Stage stage, State state) noexcept override
        {
            if (stage != Stage::Save) { return; }
            if (state == State::Running) {
                std::ofstream(path, std::ios::binary).put('x');
            }
            failed |= state == State::Failed;
            completed |= state == State::Completed;
        }
    } observer;
    observer.path = archive;
    EXPECT_THROW(FileCompressor{}.compressWithReport(source, archive, &observer), std::filesystem::filesystem_error);
    EXPECT_TRUE(observer.failed);
    EXPECT_FALSE(observer.completed);
    EXPECT_EQ(read(archive), (std::vector<Byte>{'x'}));
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(directory), {}), 2);
}

TEST_F(FileCompressorTest, RoundTripsBinaryEdgeCasesWithSeparateServices)
{
    std::vector<Byte> alphabet(256);
    for (std::size_t i = 0; i < alphabet.size(); ++i) {
        alphabet[i] = static_cast<Byte>(i);
    }
    std::vector<std::vector<Byte>> cases{{}, {0}, std::vector<Byte>(9, 42), alphabet,
        {'H', 'e', 'l', 'l', 'o'}, {0xc3, 0xa9, 0, 0xf0, 0x9f, 0x8c, 0x8d}};
    auto& skewed = cases.emplace_back(alphabet);
    skewed.resize(200'000, 0);
    auto& random = cases.emplace_back(2 * 1024 * 1024 + 17);
    std::mt19937 generator(357);
    for (auto& byte : random) {
        byte = static_cast<Byte>(generator());
    }
    for (std::size_t i = 0; i < cases.size(); ++i) {
        SCOPED_TRACE(i);
        const auto source = directory / "in";
        const auto archive = directory / (std::to_string(i) + ".huf");
        const auto output = directory / std::to_string(i);
        write(source, cases[i]);
        const FileCompressor compressor;
        const auto report = compressor.compressWithReport(source, archive);
        const auto archived = read(archive);
        EXPECT_EQ(report->originalSize, cases[i].size());
        EXPECT_EQ(report->archiveSize(), archived.size());
        ASSERT_EQ(report->payloadPreview.size(), std::min(report->payloadSize(), std::uint64_t{256}));
        const auto payload = archived.begin() + static_cast<std::ptrdiff_t>(report->headerSize());
        EXPECT_TRUE(std::equal(report->payloadPreview.begin(), report->payloadPreview.end(), payload));
        if (i == 0) {
            EXPECT_FALSE(report->root);
            EXPECT_EQ(report->payloadBits, 0u);
            EXPECT_EQ(report->archiveSize(), 34u);
        } else if (i == 2) {
            ASSERT_TRUE(report->root);
            EXPECT_EQ(report->tree.at(*report->root).symbol, Byte{42});
            EXPECT_EQ(report->codes[42], (std::vector<Byte>{0}));
            EXPECT_EQ(report->payloadBits, 9u);
        }
        const FileDecompressor decompressor;
        decompressor.decompress(archive, output, cases[i].size());
        EXPECT_EQ(read(output), cases[i]);
    }
}

TEST_F(FileCompressorTest, WritesExactSingletonPayloadAndRejectsConflictingPaths)
{
    const auto source = directory / "in";
    const auto archive = directory / "out.huf";
    const std::vector<Byte> input(9, 42);
    write(source, input);
    const FileCompressor compressor;
    EXPECT_THROW(compressor.compress(source, source), std::filesystem::filesystem_error);
    EXPECT_THROW(compressor.compress(source, directory / "missing" / "out.huf"), std::filesystem::filesystem_error);
    compressor.compress(source, archive);
    const auto bytes = read(archive);
    ASSERT_EQ(bytes.size(), 38u);
    EXPECT_EQ(bytes[8], 9);
    EXPECT_EQ(bytes[16], 9);
    // Header size, name "in", one code of length 1 for byte 42, then nine zero bits.
    EXPECT_EQ(std::vector<Byte>(bytes.begin() + 28, bytes.end()),
        (std::vector<Byte>{36, 0, 2, 'i', 'n', 1, 1, 42, 0, 0}));
    EXPECT_THROW(compressor.compress(source, archive), std::filesystem::filesystem_error);
    EXPECT_EQ(read(archive), bytes);
    EXPECT_EQ(read(source), input);
}

TEST_F(FileCompressorTest, StoresUnicodeNamesAndShrinksShortText)
{
    const auto name = entrelis::format::fromUtf8("\xe0\xa6\xac\xe0\xa6\xbe\xe0\xa6\xb0\xe0\xa7\x8d\xe0\xa6\xa4\xe0\xa6\xbe.txt");
    const std::string_view text = "The bridge is open and the train is on time. The first shipment of books will reach the "
                                  "station before noon, and the carts are waiting at the bridge to carry them to the school.";
    write(directory / name, std::vector<Byte>(text.begin(), text.end()));
    const auto archive = directory / "short.huf";
    const auto report = FileCompressor{}.compressWithReport(directory / name, archive);
    EXPECT_LT(report->archiveSize(), text.size());
    EXPECT_EQ(std::filesystem::file_size(archive), report->archiveSize());
    EXPECT_EQ(FileDecompressor{}.inspect(archive).originalName, toUtf8(name));
    const auto restored = FileDecompressor{}.decompress(archive, directory / "restored");
    EXPECT_EQ(restored, report->header());
    EXPECT_EQ(read(directory / "restored"), read(directory / name));
}
