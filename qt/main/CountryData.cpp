#include "CountryData.h"

#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <QSvgRenderer>
#include <algorithm>

namespace {
QVector<CountryInfo> g_countries;
QHash<QString, int> g_indexByCode;
QVector<QPair<QString, QString>> g_lookup;
bool g_loaded = false;
}

namespace CountryData {

void init()
{
    if (g_loaded)
        return;
    g_loaded = true;

    QFile file(QStringLiteral(":/data/countries.json"));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    const QJsonArray arr = doc.array();
    g_countries.reserve(arr.size());
    for (const QJsonValue &value : arr) {
        const QJsonObject obj = value.toObject();
        CountryInfo info;
        info.code = obj.value(QStringLiteral("code")).toString().toUpper();
        info.name = obj.value(QStringLiteral("name")).toString();
        info.nameEn = obj.value(QStringLiteral("name_en")).toString();
        if (info.code.isEmpty())
            continue;
        const QJsonArray aliasArr = obj.value(QStringLiteral("aliases")).toArray();
        QStringList terms;
        terms << info.name << info.nameEn;
        for (const QJsonValue &alias : aliasArr) {
            const QString s = alias.toString().trimmed();
            if (!s.isEmpty())
                terms << s;
        }
        terms.removeDuplicates();
        info.aliases = terms;
        g_indexByCode.insert(info.code, g_countries.size());
        g_countries.push_back(info);
        for (const QString &term : terms) {
            const QString lower = term.trimmed().toLower();
            if (lower.size() >= 2)
                g_lookup.append({lower, info.code});
        }
    }
    std::sort(g_lookup.begin(), g_lookup.end(), [](const auto &a, const auto &b) {
        return a.first.size() > b.first.size();
    });
}

const QVector<CountryInfo> &countries()
{
    return g_countries;
}

QString nameForCode(const QString &code)
{
    const auto it = g_indexByCode.constFind(code.toUpper());
    if (it != g_indexByCode.constEnd())
        return g_countries[it.value()].name;
    return code.toUpper();
}

QString detectCountry(const QString &text)
{
    init();
    if (text.isEmpty())
        return {};

    const QVector<uint> ucs4 = text.toUcs4();
    for (int i = 0; i + 1 < ucs4.size(); ++i) {
        const uint a = ucs4[i];
        const uint b = ucs4[i + 1];
        if (a >= 0x1F1E6 && a <= 0x1F1FF && b >= 0x1F1E6 && b <= 0x1F1FF) {
            QString code;
            code.append(QChar(u'A' + static_cast<int>(a - 0x1F1E6)));
            code.append(QChar(u'A' + static_cast<int>(b - 0x1F1E6)));
            if (g_indexByCode.contains(code))
                return code;
        }
    }

    const QString lower = text.toLower();
    for (const auto &entry : g_lookup) {
        if (lower.contains(entry.first))
            return entry.second;
    }
    return {};
}

QString stripFlagEmoji(const QString &text)
{
    const QVector<uint> ucs4 = text.toUcs4();
    QString out;
    out.reserve(text.size());
    bool stripped = false;
    for (uint c : ucs4) {
        if ((c >= 0x1F1E6 && c <= 0x1F1FF) || c == 0xFE0F) {
            stripped = true;
            continue;
        }
        const char32_t cp = static_cast<char32_t>(c);
        out.append(QString::fromUcs4(&cp, 1));
    }
    return stripped ? out.simplified() : text;
}

QString flagPath(const QString &code)
{
    const QString lower = code.toLower();
    const QString path = QStringLiteral(":/flags/4x3/%1.svg").arg(lower);
    if (!lower.isEmpty() && QFile::exists(path))
        return path;
    return QStringLiteral(":/flags/4x3/xx.svg");
}

QIcon flagIcon(const QString &code)
{
    return QIcon(flagPath(code));
}

QPixmap flagPixmap(const QString &code, const QSize &size)
{
    const QString path = flagPath(code);
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap pixmap(size * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);

    QSvgRenderer renderer(path);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(QPointF(0, 0), QSizeF(size)), 4, 4);
    painter.setClipPath(clip);
    if (renderer.isValid())
        renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(size)));
    painter.end();
    return pixmap;
}

}
