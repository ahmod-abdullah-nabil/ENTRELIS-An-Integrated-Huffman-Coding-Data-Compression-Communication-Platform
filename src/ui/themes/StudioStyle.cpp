#include "StudioStyle.hpp"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QWidget>

namespace entrelis::ui {
namespace {

QString readStyle(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { qFatal("Missing stylesheet: %s", qPrintable(path)); }
    return QString::fromUtf8(file.readAll());
}

} // namespace

void configureApplicationStyle(QApplication& application)
{
    application.setStyle(QStringLiteral("Fusion"));
    auto font = application.font();
    font.setFamilies({QStringLiteral("Segoe UI"), font.family()});
    application.setFont(font);
    QFontDatabase::setApplicationFallbackFontFamilies(QChar::Script_Bengali,
        {"Nirmala UI", "Noto Sans Bengali", "Vrinda"});
    QFontDatabase::setApplicationFallbackFontFamilies(QChar::Script_Han,
        {"Microsoft YaHei UI", "Noto Sans CJK SC", "SimSun"});

    // Dialogs use the application palette. Each station applies its own theme.
    QPalette palette = application.style()->standardPalette();
    palette.setColor(QPalette::Window, QColor("#F2F5F0"));
    palette.setColor(QPalette::Base, Qt::white);
    palette.setColor(QPalette::AlternateBase, QColor("#F5FAF6"));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        palette.setColor(role, QColor("#122B22"));
        palette.setColor(QPalette::Disabled, role, QColor("#75877D"));
    }
    palette.setColor(QPalette::Highlight, QColor("#0C7A5C"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    application.setPalette(palette);
}

QPixmap artwork(Glyph glyph, const QColor& ink, int size)
{
    QPixmap image(size * 2, size * 2);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 24., size / 24.);
    p.setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const auto line = [&](QPolygonF points) { p.drawPolyline(points); };
    const auto circle = [&](int x, int y, double r) { p.drawEllipse(QPointF(x, y), r, r); };
    switch (glyph) {
    case Glyph::Search:
        circle(10, 10, 6.5);
        p.drawLine(15,15,21,21);
        break;
    case Glyph::NewFolder:
        line({{2,19},{2,5},{9,5},{11,7},{22,7},{22,19},{2,19}});
        p.drawLine(9,13,15,13);
        p.drawLine(12,10,12,16);
        break;
    case Glyph::Warning:
        circle(12, 12, 9.5);
        p.drawLine(12, 7, 12, 13);
        p.drawPoint(12, 17);
        break;
    case Glyph::Leaf: {
        QPainterPath shape;
        shape.moveTo(1, 19);
        shape.cubicTo(7, 2, 14, 10, 23, 3);
        shape.cubicTo(20, 14, 14, 22, 1, 19);
        QLinearGradient green(8, 20, 12, 4);
        const bool day = ink == QColor(light::emerald);
        green.setColorAt(0, QColor(day ? light::pineTeal : "#3a773a"));
        green.setColorAt(.52, QColor(day ? light::emerald : "#83ac5a"));
        green.setColorAt(1, QColor(day ? light::teaGreen : "#c0e288"));
        p.fillPath(shape, green);
        QPainterPath vein;
        vein.moveTo(0, 20);
        vein.cubicTo(8, 9, 12, 17, 22, 5);
        vein.cubicTo(14, 18, 8, 11, 0, 20);
        p.fillPath(vein, QColor(day ? light::teaGreen : "#f0f8d8"));
        break;
    }
    case Glyph::Layers:
        line({{2,7},{12,2},{22,7},{12,12},{2,7}});
        line({{2,12},{12,17},{22,12}});
        line({{2,17},{12,22},{22,17}});
        break;
    case Glyph::Bars:
        for (int i = 0; i < 3; ++i) { p.drawRoundedRect(QRectF(3 + 7*i, 14 - i*5, 4, 7 + i*5), 1, 1); }
        break;
    case Glyph::Table:
        p.drawRoundedRect(QRectF(2,4,20,16), 2, 2);
        p.drawLine(2, 9, 22, 9);
        p.drawLine(8, 9, 8, 20);
        p.drawLine(2, 14, 22, 14);
        break;
    case Glyph::Tree:
        circle(12,5,3); circle(4,18,2.7); circle(20,18,2.7);
        line({{12,8},{12,11},{4,11},{4,15}});
        line({{12,11},{20,11},{20,15}});
        break;
    case Glyph::Network:
        for (int r : {6, 10}) {
            p.drawArc(QRect(12-r,12-r,2*r,2*r),-45*16,90*16);
            p.drawArc(QRect(12-r,12-r,2*r,2*r),135*16,90*16);
        }
        circle(12,12,2);
        break;
    case Glyph::Bits:
        p.setFont(QFont("Consolas", 7, QFont::Bold));
        p.drawText(QRectF(0,0,24,12), Qt::AlignCenter, "0101");
        p.drawText(QRectF(0,11,24,12), Qt::AlignCenter, "1010");
        break;
    case Glyph::Log:
        circle(12,12,9.5);
        line({{12,6},{12,12},{16,14}});
        break;
    case Glyph::Open:
        line({{2,19},{2,5},{9,5},{11,7},{20,7},{20,10}});
        line({{2,19},{5,10},{22,10},{19,19},{2,19}});
        break;
    case Glyph::Archive:
        p.drawRoundedRect(QRectF(2,4,20,5),1,1);
        line({{4,9},{4,20},{20,20},{20,9}});
        p.drawLine(10,13,14,13);
        break;
    case Glyph::Encode: line({{6,3},{21,12},{6,21},{6,3}}); break;
    case Glyph::Decode:
        line({{3,15},{3,20},{21,20},{21,15}});
        [[fallthrough]];
    case Glyph::Down:
        p.drawLine(12,3,12,16); line({{6,10},{12,16},{18,10}}); break;
    case Glyph::Up: p.drawLine(12,21,12,5); line({{6,11},{12,5},{18,11}}); break;
    case Glyph::Send:
        line({{2,10},{22,2},{15,22},{11,13},{2,10}});
        p.drawLine(11,13,22,2);
        break;
    case Glyph::Reset:
        p.drawArc(QRectF(3,3,18,18),150*16,-300*16);
        line({{3,3},{3,9},{9,9}}); break;
    case Glyph::Sample:
    case Glyph::File:
        line({{4,2},{15,2},{20,7},{20,22},{4,22},{4,2}});
        line({{14,2},{14,8},{20,8}});
        p.drawLine(8,12,16,12);
        p.drawLine(8,16,14,16);
        break;
    case Glyph::Moon: {
        QPainterPath moon;
        moon.moveTo(10,3);
        moon.cubicTo(6,13,14,18,21,14);
        moon.cubicTo(18,25,3,23,3,12);
        moon.quadTo(3,5,10,3);
        p.drawPath(moon);
        break;
    }
    case Glyph::Sun:
        circle(12,12,4.5);
        p.translate(12,12);
        for (int i=0; i<8; ++i) { p.drawLine(0,8,0,10); p.rotate(45); }
        break;
    case Glyph::Fit:
        p.translate(12,12);
        for (int i=0; i<4; ++i) { line({{-9,-4},{-9,-9},{-4,-9}}); p.rotate(90); }
        break;
    case Glyph::Arrow: p.drawLine(3,12,21,12); line({{15,6},{21,12},{15,18}}); break;
    case Glyph::Home:
        line({{2,11},{12,2},{22,11}});
        line({{5,9},{5,21},{10,21},{10,14},{14,14},{14,21},{19,21},{19,9}});
        break;
    case Glyph::Settings:
        circle(12,12,3.5);
        circle(12,12,8);
        p.translate(12,12);
        p.setPen(QPen(ink, 2.5, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 8; ++i) { p.drawLine(0,8,0,10); p.rotate(45); }
        break;
    case Glyph::Laptop:
        p.drawRoundedRect(QRectF(3,4,18,13), 1, 1);
        p.drawLine(1,20,23,20);
        break;
    case Glyph::Duplex:
        line({{3,7},{21,7},{16,2}});
        line({{21,17},{3,17},{8,22}});
        break;
    case Glyph::Menu:
        for (int y : {5, 12, 19}) { p.drawLine(3, y, 21, y); }
        break;
    case Glyph::Guide:
        line({{12,6},{7,4},{2,4},{2,18},{7,18},{12,20},{17,18},{22,18},{22,4},{17,4},{12,6},{12,20}});
        break;
    case Glyph::Info:
        circle(12,12,9.5);
        p.drawPoint(12,7);
        line({{10,11},{12,11},{12,17},{14,17}});
        break;
    case Glyph::Exit:
        line({{10,4},{4,4},{4,20},{10,20}});
        line({{16,7},{21,12},{16,17}});
        p.drawLine(9,12,21,12);
        break;
    }
    return image;
}

void decorate(QObject* target, Glyph glyph)
{
    target->setProperty("glyph", int(glyph));
}

void setErrorState(QLabel* label, bool error)
{
    if (label->property("error").toBool() == error) { return; }
    label->setProperty("error", error);
    label->style()->unpolish(label);
    label->style()->polish(label);
    label->update();
}

bool darkTheme(const QWidget& widget)
{
    return widget.window()->property("stationDark").toBool();
}

void styleStation(QWidget& station, bool dark, bool compact)
{
    station.window()->setProperty("stationDark", dark);
    const auto color = [dark](const char* light, const char* night) {
        return QString::fromLatin1(dark ? night : light);
    };
    const auto canvas = color("#F2F5F0", "#080f19");
    const auto surface = color("#FFFFFF", "#142331");
    const auto tint = color("#F5FAF6", "#192d3a");
    const auto stroke = color("#CCDFD3", "#324b5a");
    const auto ink = color("#122B22", "#edf8ff");
    const auto muted = color(light::mossSlate, "#b5ccd7");
    const auto accent = color(light::emerald, "#6bebc4");
    const auto selected = color(light::teaGreen, "#18534d");
    const auto blue = color("#2E6B82", "#75ceff");
    QPalette palette = station.palette();
    palette.setColor(QPalette::Window, QColor(canvas));
    palette.setColor(QPalette::WindowText, QColor(ink));
    palette.setColor(QPalette::Text, QColor(ink));
    palette.setColor(QPalette::Base, QColor(surface));
    palette.setColor(QPalette::Button, QColor(tint));
    palette.setColor(QPalette::ButtonText, QColor(ink));
    palette.setColor(QPalette::AlternateBase, QColor(tint));
    palette.setColor(QPalette::Highlight, QColor(selected));
    palette.setColor(QPalette::HighlightedText, QColor(ink));
    palette.setColor(QPalette::PlaceholderText, QColor(muted));
    palette.setColor(QPalette::Accent, QColor(dark ? selected : accent));
    station.setPalette(palette);
    QString style = readStyle(":/studio/styles/station.qss");
    if (!dark) {
        style += readStyle(":/studio/styles/light.qss");
        style.replace("@sky", light::paleSky).replace("@tea", light::teaGreen)
            .replace("@pine", light::pineTeal);
    }
    if (compact) {
        style += QStringLiteral(R"css(
            QWidget, QTableView { font-size: 13px; }
            QLabel[role="studioTitle"] { font-size: 21px; }
            QLabel[role="brandTitle"] { font-size: 23px; }
            QLabel[role="small"], QLabel[role="legend"] { font-size: 12px; }
            QLabel[role="sectionHeading"], QLabel[role="fileName"] { font-size: 15px; }
            QLabel[role="saved"] { font-size: 13px; padding: 2px 4px; }
            QPushButton[role="stationNav"] { font-size: 13px; min-height: 36px; padding: 0 7px; }
            QPushButton[role="tool"] { padding: 5px 6px; font-size: 13px; min-height: 24px; }
            QHeaderView::section { font-size: 12px; padding: 1px; }
            QLabel[role="metricLabel"] { font-size: 12px; }
            QLabel[role="hexHeader"] { font-size: 12px; }
            QPushButton[role="mini"] { min-height: 19px; padding: 0px 5px; }
            QPlainTextEdit#studioBits { font-size: 15px; padding: 4px; }
            QPlainTextEdit#studioHex { font-size: 12px; }
        )css");
    }
    style.replace("@primarytop", color("#0D8061", "#0c9576")).replace("@primarybottom", color(light::pineTeal, "#00634f"))
        .replace("@navtop", color(light::teaGreen, "#1e6054")).replace("@navbottom", color(light::teaGreen, "#103c3d"))
        .replace("@navink", color(light::pineTeal, "#ceffed")).replace("@navrim", color(light::teaGreen, "#44d3a4"))
        .replace("@top", color("#FFFFFF", "#273f4d")).replace("@bottom", color("#FBFDFC", "#172736"))
        .replace("@panel", color("#FFFFFF", "#101e2b")).replace("@brand", color(light::pineTeal, "#effbf8"))
        .replace("@heading", "\"Segoe UI\"").replace("@ridge", color("#E7F2EC", "#1c4144"))
        .replace("@rule", color("#E2EDE6", "#263c4a")).replace("@cap", color("#E8F4EE", "#355266"))
        .replace("@stem", color(light::paleSky, "#233849")).replace("@rim", color("#AFCABC", "#446475"))
        .replace("@lead", color(light::emerald, "#2caae6")).replace("@tail", color(light::pineTeal, "#14669c"));
    style.replace("@canvas", canvas).replace("@surface", surface).replace("@stroke", stroke)
        .replace("@ink", ink).replace("@muted", muted).replace("@accent", accent).replace("@tint", tint)
        .replace("@selected", selected).replace("@hover", color("#E5F3EB", "#18534d"))
        .replace("@blue", blue).replace("@disabled", color("#75877D", "#96acba"))
        .replace("@error", color("#A03A2B", "#ffada5"))
        .replace("@tableHead", color(light::paleSky, "#1b3241"))
        .replace("@stream", color("#EDF6EF", "#0b1924"))
        .replace("@handle", color("#7FA79A", "#496879"));
    station.setStyleSheet(style);
    for (auto* action : station.findChildren<QAction*>()) {
        if (!action->property("glyph").isValid()) { continue; }
        const auto glyph = Glyph(action->property("glyph").toInt());
        QIcon icon(artwork(glyph, QColor(accent)));
        icon.addPixmap(artwork(glyph, QColor(muted)), QIcon::Disabled);
        action->setIcon(icon);
    }
    for (auto* widget : station.findChildren<QWidget*>()) {
        if (!widget->property("glyph").isValid()) { continue; }
        const auto glyph = Glyph(widget->property("glyph").toInt());
        if (auto* button = qobject_cast<QAbstractButton*>(widget)) {
            const bool nav = button->property("role") == "stationNav";
            const bool white = button->property("workflowPrimary").toBool() || button->objectName() == "sendArchive"
                || button->property("role") == "primary" || (!dark && button->property("inverted").toBool());
            QIcon icon(artwork(glyph, white ? Qt::white : QColor(nav ? (dark ? "#eff6ee" : light::teaGreen) : accent)));
            icon.addPixmap(artwork(glyph, QColor(nav ? (dark ? "#f3ffe8" : light::pineTeal) : accent)), QIcon::Normal, QIcon::On);
            icon.addPixmap(artwork(glyph, QColor(dark ? muted : "#75877D")), QIcon::Disabled);
            button->setIcon(icon);
        } else if (auto* label = qobject_cast<QLabel*>(widget)) {
            const auto ink = dark ? "#75efbe" : label->property("inverted").toBool() ? light::teaGreen : light::emerald;
            label->setPixmap(artwork(glyph, QColor(ink), label->minimumHeight()));
        }
    }
}

} // namespace entrelis::ui
