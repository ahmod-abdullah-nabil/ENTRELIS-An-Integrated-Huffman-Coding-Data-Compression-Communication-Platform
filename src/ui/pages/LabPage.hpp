#pragma once

#include "format/CompressionReport.hpp"

#include <QWidget>

class QPushButton;

namespace entrelis::ui {

class CompressionAnalysis;
class Construction;
class Playground;

class LabPage final : public QWidget
{
    Q_OBJECT
public:
    LabPage();
    void showExplorer(int symbol = -1);
    void setReport(const format::CompressionSnapshot& report);
    void refreshTheme();
    void setSaveAvailable(bool available);

signals:
    void saveBinary(const QByteArray& bytes);
    void saveBits(const QByteArray& bytes);

private:
    QPushButton* explorerTab_;
    CompressionAnalysis* explorer_;
    Construction* construction_;
    Playground* playground_;
};

} // namespace entrelis::ui
