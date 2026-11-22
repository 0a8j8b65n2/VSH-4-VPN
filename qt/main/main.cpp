#include <QApplication>
#include <QFile>
#include "MainScreen/MainScreen.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("VSH VPN");
    app.setOrganizationName("VSH");

    QFile styleFile(":/styles/main.qss");
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(styleFile.readAll()));
    }

    MainScreen window;
    window.show();

    return app.exec();
}
