#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace VlessLink {
bool looksLikeLink(const QString &text);
QStringList extractLinks(const QString &text);
bool parse(const QString &link, QJsonObject *raw, QString *error = nullptr);
}
