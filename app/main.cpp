#include "ui/MainWindow.hpp"
#include "ui/themes/StudioStyle.hpp"

#include <QApplication>
#include <QString>

int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    application.setOrganizationName(QStringLiteral("ENTRELIS"));
    application.setApplicationName(QStringLiteral("ENTRELIS"));
    entrelis::ui::configureApplicationStyle(application);

    entrelis::ui::MainWindow window;
    window.show();

    return application.exec();
}
