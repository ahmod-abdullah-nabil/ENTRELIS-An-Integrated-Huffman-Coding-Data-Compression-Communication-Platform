#pragma once

class QString;
class QWidget;

namespace entrelis::ui {

enum class InputKind { Source, Archive };

QString chooseInputFile(QWidget* station, const QString& folder, InputKind kind);

} // namespace entrelis::ui
