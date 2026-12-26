#pragma once

#include <QIcon>

class QApplication;
class QLabel;
class QWidget;

namespace entrelis::ui {

// Shared by the light stylesheet and the custom-painted controls.
namespace light {
inline constexpr char paleSky[] = "#C6E0EA";
inline constexpr char teaGreen[] = "#CFEBDA";
inline constexpr char pineTeal[] = "#0A4638";
inline constexpr char mossSlate[] = "#5E7267";
inline constexpr char emerald[] = "#0C7A5C";
} // namespace light

enum class Glyph {
    Leaf, Layers, Bars, Table, Tree, Network, Bits, Log, Open, Archive, Encode, Decode,
    Send, Reset, File, Sample, Moon, Sun, Fit, Up, Down, Arrow, Home, Settings, Laptop, Duplex, Menu,
    Guide, Info, Exit, Warning, Search, NewFolder
};

void configureApplicationStyle(QApplication& application);
QPixmap artwork(Glyph glyph, const QColor& ink, int size = 20);
void decorate(QObject* target, Glyph glyph);
void setErrorState(QLabel* label, bool error);
void styleStation(QWidget& station, bool dark, bool compact);
bool darkTheme(const QWidget& widget);

} // namespace entrelis::ui
