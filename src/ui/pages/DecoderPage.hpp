#pragma once

#include "format/CompressionReport.hpp"

#include <QByteArray>
#include <QWidget>
#include <array>

class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace entrelis::ui {

class DecoderPage final : public QWidget
{
    Q_OBJECT
public:
    explicit DecoderPage(QWidget* parent);
    void setAvailable(bool idle);
    void clear();
    void showArchive(const QString& path, const format::CompressionReport& report,
        const QByteArray& preview, bool verified);
    void showSaved(const QString& destination);
    void showMessage(const QString& message, bool failure = false);

signals:
    void chooseArchive();
    void saveFile();
    void saveBinary();
    void saveBits();
    void inspectTree();
    void inspectCodes();

private:
    bool eventFilter(QObject* object, QEvent* event) override;
    void refreshPreview();
    QWidget* dropArea_{};
    QWidget* details_{};
    QLabel* message_{};
    QLabel* name_{};
    QLabel* location_{};
    QLabel* previewNote_{};
    QLabel* result_{};
    std::array<QLabel*, 4> metrics_{};
    QPlainTextEdit* preview_{};
    QPushButton* textMode_{};
    QPushButton* hexMode_{};
    QPushButton* bitsMode_{};
    QPushButton* saveBits_{};
    QPushButton* save_{};
    QPushButton* binary_{};
    QPushButton* choose_{};
    QPushButton* replace_{};
    QByteArray bytes_;
    QString previewText_;
    bool loaded_{};
};

} // namespace entrelis::ui
