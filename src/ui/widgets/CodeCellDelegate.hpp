#pragma once

#include <QStyledItemDelegate>

namespace entrelis::ui {

class CodeCellDelegate final : public QStyledItemDelegate
{
public:
    enum Role { MaximumRole = Qt::UserRole + 1 };
    enum class Cell { Symbol, Code, Contribution };

    CodeCellDelegate(Cell cell, bool compact, QObject* parent);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    Cell cell_;
    bool compact_;
};

} // namespace entrelis::ui
