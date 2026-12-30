#include "PanelSplitter.hpp"

#include "persistence/settings/Preferences.hpp"
#include "ui/themes/StudioStyle.hpp"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <utility>

namespace entrelis::ui {
namespace {

class Grip final : public QSplitterHandle
{
public:
    explicit Grip(PanelSplitter* owner) : QSplitterHandle(owner->orientation(), owner)
    {
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName(orientation() == Qt::Horizontal ? tr("Resize columns") : tr("Resize rows"));
        setToolTip(tr("Drag or use the arrow keys to resize. Double-click to restore this group."));
    }

private:
    void paintEvent(QPaintEvent*) override
    {
        const bool dark = darkTheme(*this);
        const bool active = underMouse() || hasFocus();
        const QColor ink = active ? QColor(dark ? "#6bebc4" : light::emerald)
                                  : QColor(dark ? "#496879" : "#9BB9AC");
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(ink, active ? 4 : 3, Qt::SolidLine, Qt::RoundCap));
        const int extent = active ? 22 : 12;
        const QPoint delta = orientation() == Qt::Horizontal ? QPoint(0, extent) : QPoint(extent, 0);
        painter.drawLine(rect().center() - delta, rect().center() + delta);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            static_cast<PanelSplitter*>(splitter())->resetSizes();
            return;
        }
        QSplitterHandle::mouseDoubleClickEvent(event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        const bool across = orientation() == Qt::Horizontal;
        const int delta = event->modifiers().testFlag(Qt::ShiftModifier) ? 32 : 8;
        const int position = across ? x() : y();
        if (event->key() == (across ? Qt::Key_Left : Qt::Key_Up)) { moveSplitter(position - delta); }
        else if (event->key() == (across ? Qt::Key_Right : Qt::Key_Down)) { moveSplitter(position + delta); }
        else if (event->key() == Qt::Key_Home) { static_cast<PanelSplitter*>(splitter())->resetSizes(); }
        else { QSplitterHandle::keyPressEvent(event); }
    }
};

} // namespace

// Resizable panels - restore a saved split and remember user adjustments.
PanelSplitter::PanelSplitter(Qt::Orientation direction, const char* group, QList<int> defaults)
    : QSplitter(direction), defaults_(std::move(defaults)), custom_(preferences::panelSizes(group))
{
    setObjectName(group);
    setChildrenCollapsible(false);
    setHandleWidth(11);
    if (custom_.size() != defaults_.size() || custom_.contains(0)) { custom_.clear(); }
    connect(this, &QSplitter::splitterMoved, this, [this] {
        custom_ = sizes();
        preferences::setPanelSizes(objectName(), custom_);
        emit sizesEdited(custom_);
    });
}

QSplitterHandle* PanelSplitter::createHandle()
{
    return new Grip(this);
}

void PanelSplitter::showEvent(QShowEvent* event)
{
    QSplitter::showEvent(event);
    setSizes(custom_.isEmpty() ? defaults_ : custom_);
}

void PanelSplitter::applySizes(const QList<int>& sizes)
{
    custom_ = sizes;
    setSizes(custom_.isEmpty() ? defaults_ : custom_);
}

void PanelSplitter::setDefaults(QList<int> sizes)
{
    defaults_ = std::move(sizes);
    if (custom_.isEmpty()) { setSizes(defaults_); }
}

void PanelSplitter::resetSizes()
{
    preferences::setPanelSizes(objectName(), {});
    applySizes({});
    emit sizesEdited({});
}

void PanelSplitter::alignWith(PanelSplitter* other)
{
    // Paired columns share a setting. Programmatic setSizes never emits splitterMoved.
    Q_ASSERT(objectName() == other->objectName());
    connect(this, &PanelSplitter::sizesEdited, other, &PanelSplitter::applySizes);
    connect(other, &PanelSplitter::sizesEdited, this, &PanelSplitter::applySizes);
}

} // namespace entrelis::ui
