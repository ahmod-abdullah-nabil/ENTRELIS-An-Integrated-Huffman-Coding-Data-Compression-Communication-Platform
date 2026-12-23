#pragma once

#include <QSplitter>

namespace entrelis::ui {

// Only explicit user moves are saved. Automatic layout changes stay local to this window.
class PanelSplitter final : public QSplitter
{
    Q_OBJECT

public:
    PanelSplitter(Qt::Orientation direction, const char* group, QList<int> defaults);
    void resetSizes();
    void setDefaults(QList<int> sizes);
    void alignWith(PanelSplitter* other);

signals:
    void sizesEdited(const QList<int>& sizes);

private:
    QSplitterHandle* createHandle() override;
    void showEvent(QShowEvent* event) override;
    void applySizes(const QList<int>& sizes);
    QList<int> defaults_;
    QList<int> custom_;
};

} // namespace entrelis::ui
