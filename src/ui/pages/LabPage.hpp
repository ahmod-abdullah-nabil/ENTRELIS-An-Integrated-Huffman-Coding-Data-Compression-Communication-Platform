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
public:
    LabPage();
    void showExplorer();
    void setReport(const format::CompressionSnapshot& report);
    void refreshTheme();

private:
    QPushButton* explorerTab_;
    CompressionAnalysis* explorer_;
    Construction* construction_;
    Playground* playground_;
};

} // namespace entrelis::ui
