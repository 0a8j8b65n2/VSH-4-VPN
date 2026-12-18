#pragma once

#include <QHash>
#include <QIcon>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

struct CountryInfo {
    QString code;
    QString name;
    QString nameEn;
    QStringList aliases;
};

namespace CountryData {
void init();
const QVector<CountryInfo> &countries();
QString nameForCode(const QString &code);
QString detectCountry(const QString &text);
QString stripFlagEmoji(const QString &text);
QString flagPath(const QString &code);
QIcon flagIcon(const QString &code);
QPixmap flagPixmap(const QString &code, const QSize &size);
}
