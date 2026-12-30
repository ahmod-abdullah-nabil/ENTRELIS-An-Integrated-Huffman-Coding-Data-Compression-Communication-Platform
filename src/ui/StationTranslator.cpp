#include "StationTranslator.hpp"

#include <QFile>
#include <QJsonDocument>

namespace entrelis::ui {

// Interface language - load the saved locale's catalog at startup.
StationTranslator::StationTranslator(const QString& language)
{
    if (language != "zh_CN" && language != "bn_BD") { return; }
    QFile file(":/studio/i18n/" + language + ".json");
    if (file.open(QIODevice::ReadOnly)) {
        messages_ = QJsonDocument::fromJson(file.readAll()).object();
    }
    if (isEmpty()) { qWarning("Missing or invalid ENTRELIS translations"); }
}

// Translation lookup - translate interface labels, not user text or file contents.
QString StationTranslator::translate(const char*, const char* source, const char*, int) const
{
    return messages_.value(QString::fromUtf8(source)).toString();
}

} // namespace entrelis::ui
