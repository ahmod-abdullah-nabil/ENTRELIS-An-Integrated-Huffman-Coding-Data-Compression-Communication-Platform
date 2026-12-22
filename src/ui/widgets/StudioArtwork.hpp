#pragma once

#include <QLabel>
#include <QWidget>

namespace entrelis::ui {

class StationBanner final : public QWidget
{
    void paintEvent(QPaintEvent*) override;
};

class StationRail final : public QWidget
{
public:
    StationRail();

private:
    void paintEvent(QPaintEvent*) override;
    QPixmap foliage_;
};

class FileTile final : public QLabel
{
    void paintEvent(QPaintEvent*) override;
};

void paintTreeBackdrop(QPainter& painter, const QRect& bounds, bool dark);

} // namespace entrelis::ui
