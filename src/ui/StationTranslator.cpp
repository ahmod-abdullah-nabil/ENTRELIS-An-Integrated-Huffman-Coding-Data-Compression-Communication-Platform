#include "StationTranslator.hpp"

#include <QFile>
#include <QJsonDocument>

namespace entrelis::ui {

StationTranslator::StationTranslator(const QString& language)
{
    if (language != "zh_CN" && language != "bn_BD") { return; }
    QFile file(":/studio/i18n/" + language + ".json");
    if (file.open(QIODevice::ReadOnly)) {
        messages_ = QJsonDocument::fromJson(file.readAll()).object();
    }
    if (isEmpty()) { qWarning("Missing or invalid ENTRELIS translations"); }
}

QString StationTranslator::translate(const char*, const char* source, const char*, int) const
{
    return messages_.value(QString::fromUtf8(source)).toString();
}

} // namespace entrelis::ui
