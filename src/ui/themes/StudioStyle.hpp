#pragma once

#include <QIcon>

class QApplication;
class QLabel;
class QWidget;

namespace entrelis::ui {

// Shared by the light stylesheet and the custom-painted controls.
namespace light {
inline constexpr char paleSky[] = "#C1DBE3";
inline constexpr char teaGreen[] = "#C7DFC5";
inline constexpr char pineTeal[] = "#034C3C";
inline constexpr char ashBrown[] = "#6F584B";
inline constexpr char emerald[] = "#12664F";
} // namespace light

enum class Glyph {
    Leaf, Layers, Bars, Table, Tree, Network, Bits, Log, Open, Archive, Encode, Decode,
    Send, Reset, File, Sample, Moon, Sun, Fit, Up, Down, Arrow, Home, Settings, Laptop, Duplex, Menu,
    Guide, Info, Exit
};

void configureApplicationStyle(QApplication& application);
QPixmap artwork(Glyph glyph, const QColor& ink, int size = 20);
void decorate(QObject* target, Glyph glyph);
void setErrorState(QLabel* label, bool error);
void styleStation(QWidget& station, bool dark, bool compact);
bool darkTheme(const QWidget& widget);

} // namespace entrelis::ui
