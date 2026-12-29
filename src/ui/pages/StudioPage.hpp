#pragma once

#include "format/CompressionReport.hpp"

#include <QWidget>
#include <array>

class QPlainTextEdit;
class QLabel;
class QProgressBar;
class QPushButton;

namespace entrelis::ui {

class CompressionAnalysis;
class ArchivePreview;
class PanelSplitter;

QString hexDump(const QByteArray& bytes, int width = 16);

class StudioPage final : public QWidget
{
    Q_OBJECT

public:
    explicit StudioPage(QWidget* parent);
    QPushButton* editButton() const { return edit_; }
    void display(const QString& file, quint64 size, const format::CompressionSnapshot& report,
        const QString& stream, const QByteArray& archive, bool sample, bool sent, bool decoded);
    void endpoint(const QString& listener, const QString& peer, bool received);
    void progress(bool incoming, qint64 bytes, qint64 total);
    void refreshTheme();
    void verifiedSend(qint64 milliseconds, double kibPerSecond);
    void verifiedReceipt();
    void clearStatistics();

signals:
    void navigate(int page);

private:
    void resizeEvent(QResizeEvent* event) override;
    void updateLayout();
    std::array<QLabel*, 6> captions_{};
    std::array<QLabel*, 4> stats_{};
    int sentCount_{};
    int receivedCount_{};
    QWidget* statistics_{};
    PanelSplitter* rows_{};
    PanelSplitter* fileColumn_{};
    PanelSplitter* reportColumn_{};
    QLabel* checksum_{};
    QPushButton* edit_{};
    QLabel* treeStep_{};
    QLabel* listener_{};
    QLabel* hexHeader_{};
    std::array<QLabel*, 5> stages_{}, annotations_{};
    std::array<CompressionAnalysis*, 3> analyses_{};
    std::array<QLabel*, 6> metrics_{};
    std::array<QProgressBar*, 2> progress_{};
    std::array<QLabel*, 2> counts_{};
    QLabel* name_{};
    QLabel* size_{};
    QLabel* type_{};
    QLabel* bitCount_{};
    QLabel* archiveSize_{};
    QLabel* local_{};
    QLabel* remote_{};
    QLabel* incoming_{};
    QPlainTextEdit* bits_{};
    ArchivePreview* hex_{};
    format::CompressionSnapshot rendered_;
};

} // namespace entrelis::ui
