#include "Theme.h"

#include <QApplication>
#include <QFile>

QString Theme::normalize(const QString &name)
{
    return name == QStringLiteral("light") ? QStringLiteral("light") : QStringLiteral("dark");
}

void Theme::apply(const QString &name)
{
    const QString theme = normalize(name);
    QFile file(theme == QStringLiteral("light")
                   ? QStringLiteral(":/styles/light.qss")
                   : QStringLiteral(":/styles/dark.qss"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qApp->setStyleSheet(QString::fromUtf8(file.readAll()));
    }
}
