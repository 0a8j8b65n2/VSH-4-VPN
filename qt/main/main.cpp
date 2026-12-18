#include <QApplication>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QStyleFactory>
#include "MainScreen/MainScreen.h"

int main(int argc, char *argv[])
{
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    app.setApplicationName(QStringLiteral("VSH VPN"));
    app.setOrganizationName(QStringLiteral("VSH"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    app.setDesktopFileName(QStringLiteral("vshvpn"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/vshvpn.svg")));

    MainScreen window;
    window.show();

    return app.exec();
}
