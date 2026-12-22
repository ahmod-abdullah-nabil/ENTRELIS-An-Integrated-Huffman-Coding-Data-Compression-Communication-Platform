#include "StudioArtwork.hpp"

#include "ui/themes/StudioStyle.hpp"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

static void registerArtwork()
{
    Q_INIT_RESOURCE(botanical);
}

namespace entrelis::ui {
namespace {

void paintRibbon(QPainter& painter, const QRectF& area, bool dark, bool banner)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(area.topLeft());
    painter.scale(area.width() / 500., area.height() / 200.);
    const auto contour = [banner](double t) {
        QPainterPath path;
        if (banner) {
            path.moveTo(0, 222);
            path.cubicTo(160, 212 - t * 84, 159, 250 + t * 10, 259, 84 + t * 72);
            path.cubicTo(352, -76 + t * 90, 380, -60 + t * 86, 500, -44 + t * 20);
        } else {
            path.moveTo(-10, 117 + t * 53);
            path.cubicTo(108, 70 + t * 6, 138, 174 - t * 55, 244, 116 - t * 17);
            path.cubicTo(361, 53 + t * 50, 375, 97 - t * 6, 515, 27 + t * 47);
        }
        return path;
    };
    for (int i = 0; i < 3; ++i) {
        auto band = contour(i * .35);
        band.connectPath(contour((i + 1) * .35).toReversed());
        band.closeSubpath();
        QLinearGradient fill(0, 0, 500, 0);
        const QColor color(dark ? (banner ? "#7cf8c9" : "#34dabb") :
            i == 0 ? light::paleSky : i == 1 ? light::teaGreen : light::emerald);
        const auto weight = dark ? (banner ? 118 : 44) - i * (banner ? 16 : 6)
                                 : (i == 2 ? (banner ? 58 : 14) : (banner ? 224 : 98));
        const auto stop = [&](double x, int opacity) {
            auto c = color;
            c.setAlpha(opacity);
            fill.setColorAt(x, c);
        };
        stop(0, banner ? 0 : weight / 2);
        stop(.18, banner ? weight / 2 : weight);
        stop(.44, banner ? weight : 3);
        stop(.72, banner ? weight / 2 : weight / 3);
        stop(1, banner ? 0 : weight);
        painter.fillPath(band, fill);
    }
    if (dark) {
        for (int i = 0; i < 28; ++i) {
            QPen pen(QColor(178, 234, 197, (banner ? 54 : 26) - i / 2));
            pen.setCosmetic(true);
            painter.strokePath(contour(i / 28.), pen);
        }
    }
    painter.restore();
}

} // namespace

void StationBanner::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const bool dark = darkTheme(*this);
    QLinearGradient fill(0, 0, width(), height());
    fill.setColorAt(0, QColor(dark ? "#123634" : "#ffffff"));
    fill.setColorAt(.45, QColor(dark ? "#112330" : "#ffffff"));
    fill.setColorAt(1, QColor(dark ? "#0b1826" : "#f2f8f7"));
    painter.fillRect(rect(), fill);
    const int length = std::clamp(width() / 3, 320, 650);
    paintRibbon(painter, QRectF(width() - 306 - length, 0, length, height()), dark, true);
    painter.setPen(QColor(dark ? "#2e525e" : light::paleSky));
    painter.drawLine(0, height()-1, width(), height()-1);
}

StationRail::StationRail()
{
    static const auto asset = [] {
        registerArtwork();
        return QPixmap(":/studio/images/foliage.png");
    }();
    foliage_ = asset;
}

void StationRail::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const bool dark = darkTheme(*this);
    const QColor base(dark ? "#071720" : light::pineTeal);
    QLinearGradient forest(0, 0, width(), height() * .48);
    forest.setColorAt(0, QColor(dark ? "#102e32" : light::pineTeal));
    forest.setColorAt(.55, QColor(dark ? "#0c2030" : "#0a5947"));
    forest.setColorAt(1, base);
    painter.fillRect(rect(), forest);

    const int extent = std::clamp(height() - 405, 185, int(width() * 1.66));
    const QRect art(0, height() - extent, width(), extent);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(art, foliage_);
    QLinearGradient fade(art.topLeft(), art.bottomLeft());
    fade.setColorAt(0, base);
    fade.setColorAt(.34, QColor(dark ? "#33102128" : "#6912664f"));
    fade.setColorAt(.64, QColor(dark ? "#49071c26" : "#5212664f"));
    fade.setColorAt(.87, QColor(dark ? "#dd0a181b" : "#e0034c3c"));
    fade.setColorAt(1, QColor(dark ? "#0b181b" : light::pineTeal));
    painter.fillRect(art, fade);
    painter.setPen(QColor(210, 233, 217, 45));
    painter.drawLine(width()-1, 0, width()-1, height());
}

void FileTile::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = darkTheme(*this);
    const auto w = width()-3., h = height()-4., fold = w * .32;
    p.translate(1.5, 1);
    QPainterPath outline;
    outline.moveTo(5, 0);
    outline.lineTo(w-fold, 0);
    outline.lineTo(w, fold);
    outline.lineTo(w, h-5);
    outline.quadTo(w, h, w-5, h);
    outline.lineTo(5, h);
    outline.quadTo(0, h, 0, h-5);
    outline.lineTo(0, 5);
    outline.quadTo(0, 0, 5, 0);
    QLinearGradient paper(0, 0, w, h);
    paper.setColorAt(0, QColor(dark ? "#438c86" : "#eaf4f6"));
    paper.setColorAt(1, QColor(dark ? "#145060" : light::paleSky));
    p.fillPath(outline.translated(0, 2), QColor(0, 30, 15, 35));
    p.fillPath(outline, paper);
    p.setPen(QColor(dark ? "#92bdb1" : "#8bb2bd"));
    p.drawPath(outline);
    p.setBrush(QColor(dark ? "#d4e5da" : light::emerald));
    p.drawPolygon(QPolygonF{{w-fold, 0}, {w-fold, fold}, {w, fold}});
    auto f = font();
    f.setPixelSize(text().size() > 3 ? 14 : 17);
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor(dark ? "#ffffff" : light::pineTeal));
    p.drawText(QRectF(0, fold / 1.5, w, h - fold / 1.5), Qt::AlignCenter, text());
}

void paintTreeBackdrop(QPainter& painter, const QRect& bounds, bool dark)
{
    QLinearGradient fill(bounds.topLeft(), bounds.bottomRight());
    fill.setColorAt(0, QColor(dark ? "#143637" : "#f5faf5"));
    fill.setColorAt(.48, QColor(dark ? "#0e1c29" : "#ffffff"));
    fill.setColorAt(1, QColor(dark ? "#132b3e" : "#f0f7f9"));
    painter.fillRect(bounds, fill);
    paintRibbon(painter, bounds, dark, false);
}

} // namespace entrelis::ui
