#pragma once

#include "format/CompressionReport.hpp"
#include "format/FileIo.hpp"

#include <QByteArray>
#include <QString>
#include <memory>
#include <optional>

class QTemporaryDir;

namespace entrelis::application {

struct SampleSource
{
    std::shared_ptr<QTemporaryDir> storage;
    QString path;
    QByteArray preview;
};

struct VerifiedArchive
{
    std::shared_ptr<QTemporaryDir> storage;
    QString archivePath;
    QString recoveredPath;
    QByteArray preview;
    QByteArray payloadPreview;
    quint64 originalSize{};
    quint64 payloadBits{};
    quint32 crc{};
    format::CompressionSnapshot report;
    // Set when the archive is a typed message rather than a file.
    std::optional<QString> message;
};

std::filesystem::path filePath(const QString& path);
QByteArray sampleText();
format::CompressionSnapshot sampleReport();
// The report holds the whole payload, so archivePreview() returns the complete archive to send.
format::CompressionSnapshot encodeMessage(const QString& text);
SampleSource createSample();
inline constexpr qint64 editorLimit = 1024 * 1024;
SampleSource createEditedSource(const QString& original, const QByteArray& contents);
format::CompressionSnapshot encodeFile(const QString& source, const QString& destination,
    const format::Replacement& replacement = {});
format::CompressionSnapshot analyzeFile(const QString& source);
QByteArray archivePreview(const format::CompressionReport& report);
QByteArray readPrefix(const QString& path, qint64 limit);
// A clipped UTF-8 preview can end inside a character. Never alter the archived bytes.
std::optional<QString> utf8Preview(const QByteArray& bytes, bool clipped);
QByteArray readArchiveForTransfer(const QString& path, qint64 limit);
VerifiedArchive verifyArchive(const QString& path);
VerifiedArchive verifyReceived(const QByteArray& bytes);
void saveReceivedArchive(const VerifiedArchive& archive, const QString& destination,
    const format::Replacement& replacement = {});
void saveRecovered(const VerifiedArchive& archive, const QString& destination,
    const format::Replacement& replacement = {});
QByteArray visibleBits(QByteArrayView bytes);
void exportDecodedBits(const VerifiedArchive& archive, const QString& destination,
    const format::Replacement& replacement = {});
void saveBytes(const QByteArray& bytes, const QString& destination, const format::Replacement& replacement = {});
void exportCodes(const format::CompressionReport& report, const QString& destination,
    const format::Replacement& replacement = {});

} // namespace entrelis::application
