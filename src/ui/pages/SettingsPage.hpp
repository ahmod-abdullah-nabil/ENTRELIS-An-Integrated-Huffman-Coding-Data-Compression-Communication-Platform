#pragma once

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;

namespace entrelis::ui {

class SettingsPage final : public QWidget
{
    Q_OBJECT
public:
    SettingsPage(const QList<QPair<int, QString>>& pages, const QList<QAction*>& shortcuts, QWidget* parent);

    int startPage() const;
    int logLimit() const;
    QString stationName() const;
    bool autoBuild() const;
    QString inputFolder() const;
    QString suggestedOutput(const QString& suggestion) const;
    void setVerbose(bool enabled);

signals:
    void themeRequested(bool dark);
    void verboseChanged(bool enabled);
    void logLimitChanged();
    void stationNameChanged();
    void rememberPeerChanged(bool enabled);
    void defaultsRestored();

private:
    QComboBox* start_{};
    QComboBox* limit_{};
    QLineEdit* name_{};
    QLineEdit* input_{};
    QLineEdit* output_{};
    QCheckBox* automatic_{};
    QCheckBox* verbose_{};
};

} // namespace entrelis::ui
