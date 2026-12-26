#pragma once

#include "format/CompressionReport.hpp"

#include <QWidget>

#include <functional>

namespace entrelis::ui {

QString shortSymbol(unsigned symbol);
QString codeword(const core::CanonicalCode& code);

class CompressionAnalysis final : public QWidget
{
    Q_OBJECT

public:
    enum class View { Frequencies, Tree, Codes, LessonTree, PlaygroundTree, PlaygroundCodes };

    explicit CompressionAnalysis(QWidget* parent, View view, bool compact = false);
    void setReport(format::CompressionSnapshot report);
    void refreshTheme();
    void resetColumns();
    void traceSymbol(int symbol);
    void traceProgress(qreal edges);

signals:
    void symbolPicked(int symbol);
    void inspectSymbol(int symbol);

private:
    std::function<void(int)> trace_;
    std::function<void(qreal)> progress_;
    std::function<void()> refreshTree_;
    format::CompressionSnapshot report_;
    std::function<void(const format::CompressionSnapshot&)> updateView_;
};

} // namespace entrelis::ui
