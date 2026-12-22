#pragma once

class QAction;
class QButtonGroup;
class QWidget;

namespace entrelis::ui {

void showAbout(QWidget* station, QAction* walkthrough);
void showWalkthrough(QWidget* station, QButtonGroup* navigation);

} // namespace entrelis::ui
