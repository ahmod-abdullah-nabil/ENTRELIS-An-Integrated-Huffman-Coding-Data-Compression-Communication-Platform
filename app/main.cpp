#include "ui/MainWindow.hpp"
#include "persistence/settings/Preferences.hpp"
#include "ui/StationTranslator.hpp"
#include "ui/themes/StudioStyle.hpp"

#include <QApplication>
#include <QString>

// Desktop startup - initialize Qt, load the selected language, and show the station.
int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    application.setOrganizationName(QStringLiteral("ENTRELIS"));
    application.setApplicationName(QStringLiteral("ENTRELIS"));
    entrelis::ui::StationTranslator translator(entrelis::preferences::language());
    if (!translator.isEmpty()) { application.installTranslator(&translator); }
    entrelis::ui::configureApplicationStyle(application);

    entrelis::ui::MainWindow window;
    window.show();

    return application.exec();
}
