#pragma once

#include <QJsonObject>
#include <QTranslator>

namespace entrelis::ui {

// Pages, delegates and dialogs share a single vocabulary, including Qt's stock actions.
class StationTranslator final : public QTranslator
{
public:
    explicit StationTranslator(const QString& language);
    bool isEmpty() const override { return messages_.isEmpty(); }
    QString translate(const char* context, const char* source, const char* disambiguation = nullptr,
                      int n = -1) const override;

private:
    QJsonObject messages_;
};

} // namespace entrelis::ui
