#include "CodeCellDelegate.hpp"

#include "ui/themes/StudioStyle.hpp"

#include <QApplication>
#include <QPainter>
#include <QStyle>

#include <algorithm>

namespace entrelis::ui {

CodeCellDelegate::CodeCellDelegate(Cell cell, bool compact, QObject* parent)
    : QStyledItemDelegate(parent), cell_(cell), compact_(compact) {}

void CodeCellDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    QStyleOptionViewItem item(option);
    initStyleOption(&item, index);
    const bool dark = item.widget && darkTheme(*item.widget);
    const bool selected = item.state.testFlag(QStyle::State_Selected);
    const auto value = index.data().toString();
    const auto area = item.rect.adjusted(compact_ ? 3 : 8, 1, compact_ ? -3 : -8, -2);
    const int gap = compact_ ? 2 : 3;
    int width = compact_ ? 14 : 19;
    if (cell_ == Cell::Code && !value.isEmpty()) {
        width = std::min(width, int((area.width() + gap) / value.size()) - gap);
    }
    // Keep the native elision and full tooltip when the user narrows a column.
    if (width < 11 || area.width() < item.fontMetrics.horizontalAdvance(value) || area.height() < 14) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    painter->save();
    item.text.clear();
    const auto* style = item.widget ? item.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &item, painter, item.widget);
    painter->setClipRect(area, Qt::IntersectClip);
    painter->setRenderHint(QPainter::Antialiasing);
    auto font = item.font;
    font.setBold(true);
    font.setPixelSize(compact_ ? 12 : 14);
    painter->setFont(font);
    const auto ink = QColor(dark ? "#eff6fa" : "#122b22");
    const auto box = [&](const QRect& rect, const QColor& fill, const QColor& color, const QString& label) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(rect, 4, 4);
        painter->setPen(color);
        painter->drawText(rect, Qt::AlignCenter | Qt::TextSingleLine, label);
    };
    const int height = std::min(area.height(), compact_ ? 18 : 24);
    const int top = area.top() + (area.height() - height) / 2;
    if (cell_ == Cell::Symbol) {
        const int size = std::min(area.width(), std::max(height + 4, painter->fontMetrics().horizontalAdvance(value) + 10));
        box(QRect(area.left() + (area.width() - size) / 2, top, size, height),
            QColor(dark ? "#0c1825" : "#e6efeb"), ink, value);
    } else if (cell_ == Cell::Code) {
        const int size = int(value.size()) * (width + gap) - gap;
        QRect tile(area.left() + (area.width() - size) / 2, top, width, height);
        for (const auto bit : value) {
            const bool one = bit == '1';
            const QColor positive = selected ? QColor(dark ? "#103431" : "#edfdf4")
                                             : QColor(dark ? "#16473f" : light::teaGreen);
            box(tile, one ? positive : QColor(dark ? "#293d53" : "#e5edf1"),
                one ? QColor(dark ? "#83f4c6" : light::pineTeal) : QColor(dark ? "#c7d9e9" : "#345263"), QString(bit));
            tile.translate(width + gap, 0);
        }
    } else {
        const auto maximum = index.data(MaximumRole).toULongLong();
        const auto amount = index.data(Qt::UserRole).toULongLong();
        const int label = painter->fontMetrics().horizontalAdvance(QString::number(maximum));
        const int length = area.width() - label - (compact_ ? 6 : 14);
        if (length >= 15 && maximum) {
            const int thickness = compact_ ? 5 : 7;
            QRect bar(area.left(), area.center().y() - thickness / 2, length, thickness);
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(dark ? "#304657" : "#dbe8e4"));
            painter->drawRoundedRect(bar, 3, 3);
            if (amount) {
                bar.setWidth(std::max(1, qRound(length * double(amount) / double(maximum))));
                QLinearGradient gradient(bar.topLeft(), bar.topRight());
                gradient.setColorAt(0, QColor(dark ? "#61e3c5" : "#149777"));
                gradient.setColorAt(1, QColor(dark ? "#1ba5aa" : light::emerald));
                painter->setBrush(gradient);
                painter->drawRoundedRect(bar, 3, 3);
            }
        }
        painter->setPen(ink);
        painter->drawText(area, Qt::AlignVCenter | Qt::AlignRight, value);
    }
    painter->restore();
}

} // namespace entrelis::ui
