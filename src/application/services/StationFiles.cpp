#include "StationFiles.hpp"

#include "core/coding/CanonicalCodeGenerator.hpp"
#include "core/coding/HuffmanEncoder.hpp"
#include "format/Crc32.hpp"
#include "format/FileCompressor.hpp"
#include "format/FileDecompressor.hpp"
#include "format/FileIo.hpp"
#include "format/HufSerializer.hpp"

#include <QFile>
#include <QFileInfo>
#include <QStringDecoder>
#include <QTemporaryDir>

#include <bitset>
#include <stdexcept>

namespace entrelis::application {
namespace {
constexpr qint64 previewBytes = 4096;
constexpr quint64 decodeLimit = 256ull * 1024 * 1024;
constexpr qint64 messageLimit = 64 * 1024;

[[noreturn]] void fileError(const QFile& file)
{
    throw std::runtime_error(file.errorString().toStdString());
}

void writeNew(const QString& path, const QByteArray& contents)
{
    QFile output(path);
    if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly)) { fileError(output); }
    if (output.write(contents) != contents.size() || !output.flush()) {
        const auto error = output.errorString().toStdString();
        output.remove();
        throw std::runtime_error(error);
    }
}

VerifiedArchive verify(const QString& path, const std::shared_ptr<QTemporaryDir>& storage)
{
    if (!storage->isValid()) { throw std::runtime_error(storage->errorString().toStdString()); }
    const auto recovered = storage->filePath(QStringLiteral("recovered"));
    auto report = std::make_shared<format::CompressionReport>();
    auto& payload = report->payloadPreview;
    const auto header = format::FileDecompressor{}.decompress(filePath(path), filePath(recovered), decodeLimit,
        &payload, &report->frequencies);
    report->codes = core::CanonicalCodeGenerator::generate(header.codeLengths);
    report->originalSize = header.originalSize;
    report->payloadBits = header.payloadBits;
    report->crc32 = header.crc32;
    report->outputPath = filePath(path);
    report->version = header.version;
    report->flags = header.flags;
    report->originalName = header.originalName;
    std::optional<QString> message;
    if (header.isMessage()) {
        const auto text = readPrefix(recovered, messageLimit + 1);
        if (text.size() > messageLimit) { throw std::length_error("Message exceeds the 64 KiB limit"); }
        if (!text.isValidUtf8()) { throw std::invalid_argument("Message is not valid UTF-8 text"); }
        message = QString::fromUtf8(text);
    }
    return {storage, path, recovered, readPrefix(recovered, previewBytes),
        QByteArray(reinterpret_cast<const char*>(payload.data()), static_cast<qsizetype>(payload.size())),
        header.originalSize, header.payloadBits, header.crc32, report, message};
}

std::shared_ptr<format::CompressionReport> encodeInMemory(const QByteArray& text)
{
    const auto bytes = std::span(reinterpret_cast<const core::Byte*>(text.constData()), std::size_t(text.size()));
    auto encoded = core::HuffmanEncoder::encode(bytes);
    auto report = std::make_shared<format::CompressionReport>();
    report->frequencies = core::FrequencyAnalyzer::analyze(bytes);
    report->codes = core::CanonicalCodeGenerator::generate(encoded.codeLengths);
    report->originalSize = encoded.originalSize;
    report->payloadBits = encoded.payloadBits;
    report->payloadPreview = std::move(encoded.payload);
    format::Crc32 crc;
    crc.update(bytes);
    report->crc32 = crc.value();
    return report;
}
}

std::filesystem::path filePath(const QString& path) { return std::filesystem::path(path.toStdU16String()); }

std::optional<QString> utf8Preview(const QByteArray& bytes, bool clipped)
{
    if (bytes.contains('\0') || (!clipped && !bytes.isValidUtf8())) { return std::nullopt; }
    // The streaming decoder holds an unfinished final sequence for the next block.
    QStringDecoder decoder(QStringDecoder::Utf8);
    QString result = decoder(bytes);
    if (decoder.hasError()) { return std::nullopt; }
    return result;
}

QByteArray sampleText()
{
    return QByteArray("ABRACADABRA\n").repeated(50);
}

format::CompressionSnapshot sampleReport()
{
    auto report = encodeInMemory(sampleText());
    report->originalName = "sample.txt";
    return report;
}

format::CompressionSnapshot encodeMessage(const QString& text)
{
    const auto bytes = text.toUtf8();
    if (bytes.size() > messageLimit) { throw std::length_error("Message exceeds the 64 KiB limit"); }
    auto report = encodeInMemory(bytes);
    report->flags = format::HufFileHeader::messageFlag;
    return report;
}

QByteArray archivePreview(const format::CompressionReport& report)
{
    const auto bytes = format::HufSerializer::serialize(report.header());
    QByteArray result(reinterpret_cast<const char*>(bytes.data()), qsizetype(bytes.size()));
    result.append(reinterpret_cast<const char*>(report.payloadPreview.data()), qsizetype(report.payloadPreview.size()));
    return result;
}

format::CompressionSnapshot analyzeFile(const QString& source)
{
    return format::FileCompressor{}.analyze(filePath(source));
}

format::CompressionSnapshot encodeFile(const QString& source, const QString& destination, const format::Replacement& replacement)
{
    const auto sample = source.isEmpty() ? createSample() : SampleSource{};
    return format::FileCompressor{}.compressWithReport(filePath(source.isEmpty() ? sample.path : source),
        filePath(destination), nullptr, replacement);
}

SampleSource createSample()
{
    return createEditedSource(QStringLiteral("sample.txt"), sampleText());
}

SampleSource createEditedSource(const QString& original, const QByteArray& contents)
{
    if (contents.size() > editorLimit || contents.contains('\0') || !contents.isValidUtf8()) {
        throw std::invalid_argument("Invalid editor contents");
    }
    const auto storage = std::make_shared<QTemporaryDir>();
    if (!storage->isValid()) { throw std::runtime_error(storage->errorString().toStdString()); }
    const auto path = storage->filePath(QFileInfo(original).fileName());
    writeNew(path, contents);
    return {storage, path, contents.left(previewBytes + 1)};
}

QByteArray readPrefix(const QString& path, qint64 limit)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { fileError(file); }
    const auto bytes = file.read(limit);
    if (file.error() != QFileDevice::NoError) { fileError(file); }
    return bytes;
}

QByteArray readArchiveForTransfer(const QString& path, qint64 limit)
{
    const auto bytes = readPrefix(path, limit + 1);
    if (bytes.size() > limit) { throw std::length_error("Archive exceeds the 16 MiB transfer limit"); }
    return bytes;
}

VerifiedArchive verifyArchive(const QString& path) { return verify(path, std::make_shared<QTemporaryDir>()); }

VerifiedArchive verifyReceived(const QByteArray& bytes)
{
    const auto storage = std::make_shared<QTemporaryDir>();
    if (!storage->isValid()) { throw std::runtime_error(storage->errorString().toStdString()); }
    const auto archive = storage->filePath(QStringLiteral("incoming.huf"));
    writeNew(archive, bytes);
    return verify(archive, storage);
}

void saveRecovered(const VerifiedArchive& archive, const QString& destination, const format::Replacement& replacement)
{
    const auto target = filePath(destination);
    if (replacement && std::filesystem::equivalent(filePath(archive.archivePath), target)) {
        throw std::runtime_error("Choose a destination different from the archive you are decoding.");
    }
    format::copyFile(filePath(archive.recoveredPath), target, replacement);
}

QByteArray visibleBits(QByteArrayView bytes)
{
    static const auto digits = [] {
        std::array<QByteArray, 256> table;
        for (std::size_t i = 0; i < table.size(); ++i) {
            table[i] = QByteArray::fromStdString(std::bitset<8>(i).to_string());
        }
        return table;
    }();
    QByteArray text;
    text.reserve(bytes.size() * 9);
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        if (i) { text.append(i % 8 == 0 ? '\n' : ' '); }
        text.append(digits[static_cast<unsigned char>(bytes[i])]);
    }
    return text;
}

void exportDecodedBits(const VerifiedArchive& archive, const QString& destination,
    const format::Replacement& replacement)
{
    const auto target = filePath(destination);
    if (replacement && std::filesystem::equivalent(filePath(archive.archivePath), target)) {
        throw std::runtime_error("Choose a destination different from the archive you are decoding.");
    }
    const auto source = filePath(archive.recoveredPath);
    auto input = format::detail::openInput(source);
    format::detail::StagedOutput output(target, replacement, source);
    // A text dump can be nine times the input size. Format only one block at a time.
    static_assert(format::detail::chunkSize % 8 == 0);
    format::detail::Buffer buffer;
    quint64 count = 0;
    while (!input.eof()) {
        const auto block = format::detail::readChunk(input, buffer);
        if (block.empty()) { break; }
        if (count) { output.stream().put('\n'); }
        const auto text = visibleBits(QByteArrayView(block.data(), qsizetype(block.size())));
        output.stream().write(text.constData(), text.size());
        if (!output.stream()) { throw std::ios_base::failure("Cannot write decoded bits"); }
        count += block.size();
    }
    if (count != archive.originalSize) { throw std::runtime_error("Unexpected decoded file size"); }
    output.publish();
}

void saveReceivedArchive(const VerifiedArchive& archive, const QString& destination, const format::Replacement& replacement)
{
    format::copyFile(filePath(archive.archivePath), filePath(destination), replacement);
}

void saveBytes(const QByteArray& bytes, const QString& destination, const format::Replacement& replacement)
{
    format::writeFile(filePath(destination),
        {reinterpret_cast<const core::Byte*>(bytes.constData()), std::size_t(bytes.size())}, replacement);
}

void exportCodes(const format::CompressionReport& report, const QString& destination, const format::Replacement& replacement)
{
    QByteArray contents("byte\tfrequency\tlength\tcanonical_code\n");
    for (std::size_t byte = 0; byte < report.frequencies.size(); ++byte) {
        if (report.frequencies[byte] == 0) { continue; }
        const auto& code = report.codes[byte];
        contents += QByteArray::number(byte) + '\t' + QByteArray::number(report.frequencies[byte]) + '\t' +
            QByteArray::number(code.size()) + '\t';
        for (const auto bit : code) { contents += bit ? '1' : '0'; }
        contents += '\n';
    }
    saveBytes(contents, destination, replacement);
}

} // namespace entrelis::application
