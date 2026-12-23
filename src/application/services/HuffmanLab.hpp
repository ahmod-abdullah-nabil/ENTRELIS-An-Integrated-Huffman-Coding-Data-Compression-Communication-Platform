#pragma once

#include "format/CompressionReport.hpp"

#include <QByteArray>
#include <QString>

namespace entrelis::application {

struct MergeLesson
{
    std::size_t leaves{};
    format::CompressionSnapshot canonical;

    const auto& nodes() const { return canonical->tree; }

    // Indices of the remaining roots, in priority order, after this many merges.
    std::vector<std::size_t> queue(std::size_t merges) const;
};

MergeLesson buildLesson(const format::CompressionSnapshot& report);

struct PlaygroundInput
{
    format::CompressionSnapshot report;
    QString bits;
};

struct DecodedBits
{
    QByteArray bytes;
    struct Range { int begin, end; };
    std::vector<Range> ranges;
    QString error;
};

PlaygroundInput encodePlayground(const QString& text);
DecodedBits decodePlayground(const format::CompressionReport& report, QStringView bits);

} // namespace entrelis::application
