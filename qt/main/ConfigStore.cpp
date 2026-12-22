#include "ConfigStore.h"

#include "CountryData.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QUuid>

QString ConfigEntry::protocolLine() const
{
    QStringList parts;
    if (!protocol.isEmpty())
        parts << protocol.toUpper();
    if (!security.isEmpty() && security != QStringLiteral("none"))
        parts << security.toUpper();
    if (!network.isEmpty() && network != QStringLiteral("tcp"))
        parts << network.toUpper();
    return parts.join(QStringLiteral(" · "));
}

ConfigStore::ConfigStore(QObject *parent)
    : QObject(parent)
{
}

QString ConfigStore::filePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir + QStringLiteral("/configs.json");
}

int ConfigStore::indexOf(const QString &id) const
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).id == id)
            return i;
    }
    return -1;
}

void ConfigStore::enrich(ConfigEntry &entry)
{
    entry.server.clear();
    entry.protocol.clear();
    entry.network.clear();
    entry.security.clear();

    const QJsonArray outbounds = entry.raw.value(QStringLiteral("outbounds")).toArray();
    QJsonObject chosen;
    for (const QJsonValue &value : outbounds) {
        const QJsonObject outbound = value.toObject();
        const QString proto = outbound.value(QStringLiteral("protocol")).toString().toLower();
        if (proto.isEmpty() || proto == QStringLiteral("freedom") || proto == QStringLiteral("blackhole")
            || proto == QStringLiteral("dns") || proto == QStringLiteral("loopback"))
            continue;
        if (outbound.value(QStringLiteral("tag")).toString() == QStringLiteral("proxy")) {
            chosen = outbound;
            break;
        }
        if (chosen.isEmpty())
            chosen = outbound;
    }
    if (chosen.isEmpty())
        return;

    entry.protocol = chosen.value(QStringLiteral("protocol")).toString().toLower();
    const QJsonObject stream = chosen.value(QStringLiteral("streamSettings")).toObject();
    entry.network = stream.value(QStringLiteral("network")).toString().toLower();
    if (entry.network.isEmpty())
        entry.network = QStringLiteral("tcp");
    entry.security = stream.value(QStringLiteral("security")).toString().toLower();
    if (entry.security.isEmpty())
        entry.security = QStringLiteral("none");

    const QJsonObject settings = chosen.value(QStringLiteral("settings")).toObject();
    QString address;
    int port = 0;
    if (settings.contains(QStringLiteral("vnext"))) {
        const QJsonObject first = settings.value(QStringLiteral("vnext")).toArray().at(0).toObject();
        address = first.value(QStringLiteral("address")).toString();
        port = first.value(QStringLiteral("port")).toInt();
    } else if (settings.contains(QStringLiteral("servers"))) {
        const QJsonObject first = settings.value(QStringLiteral("servers")).toArray().at(0).toObject();
        address = first.value(QStringLiteral("address")).toString();
        port = first.value(QStringLiteral("port")).toInt();
    } else {
        address = settings.value(QStringLiteral("address")).toString();
        port = settings.value(QStringLiteral("port")).toInt();
    }
    if (!address.isEmpty()) {
        entry.server = port > 0 ? address + QStringLiteral(":") + QString::number(port) : address;
    }
}

QString ConfigStore::deriveName(const ConfigEntry &entry)
{
    const QString remarks = CountryData::stripFlagEmoji(
        entry.raw.value(QStringLiteral("remarks")).toString().trimmed()).simplified();
    if (!remarks.isEmpty())
        return remarks;
    if (!entry.server.isEmpty())
        return entry.server;
    return QStringLiteral("Конфиг");
}

bool ConfigStore::validateConfig(const QJsonObject &raw, QString *error)
{
    const QJsonValue outboundsValue = raw.value(QStringLiteral("outbounds"));
    if (!outboundsValue.isArray() || outboundsValue.toArray().isEmpty()) {
        if (error)
            *error = QStringLiteral("В конфиге отсутствует массив outbounds");
        return false;
    }
    bool hasProxy = false;
    for (const QJsonValue &value : outboundsValue.toArray()) {
        const QJsonObject outbound = value.toObject();
        const QString proto = outbound.value(QStringLiteral("protocol")).toString().toLower();
        if (proto.isEmpty() || proto == QStringLiteral("freedom") || proto == QStringLiteral("blackhole")
            || proto == QStringLiteral("dns") || proto == QStringLiteral("loopback"))
            continue;
        hasProxy = true;
        break;
    }
    if (!hasProxy) {
        if (error)
            *error = QStringLiteral("В конфиге не найден проксирующий outbound");
        return false;
    }
    return true;
}

void ConfigStore::load()
{
    m_entries.clear();
    m_activeId.clear();

    QFile file(filePath());
    if (!file.exists())
        return;
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return;
    const QJsonObject root = doc.object();
    m_activeId = root.value(QStringLiteral("activeId")).toString();

    const QJsonArray arr = root.value(QStringLiteral("configs")).toArray();
    for (const QJsonValue &value : arr) {
        const QJsonObject obj = value.toObject();
        ConfigEntry entry;
        entry.id = obj.value(QStringLiteral("id")).toString();
        entry.name = CountryData::stripFlagEmoji(obj.value(QStringLiteral("name")).toString());
        entry.country = obj.value(QStringLiteral("country")).toString().toUpper();
        entry.bridgeId = obj.value(QStringLiteral("bridgeId")).toString();
        entry.raw = obj.value(QStringLiteral("raw")).toObject();
        if (entry.id.isEmpty() || !validateConfig(entry.raw))
            continue;
        enrich(entry);
        if (entry.name.isEmpty())
            entry.name = deriveName(entry);
        if (entry.country.isEmpty())
            entry.country = CountryData::detectCountry(entry.raw.value(QStringLiteral("remarks")).toString());
        if (entry.country.isEmpty())
            entry.country = CountryData::detectCountry(entry.name);
        m_entries.push_back(entry);
    }

    for (ConfigEntry &entry : m_entries) {
        if (!entry.bridgeId.isEmpty() && entry.bridgeId != QStringLiteral("direct")
            && indexOf(entry.bridgeId) < 0)
            entry.bridgeId.clear();
    }

    if (indexOf(m_activeId) < 0)
        m_activeId = m_entries.isEmpty() ? QString() : m_entries.first().id;
}

bool ConfigStore::save() const
{
    const QString path = filePath();
    const QString dir = QFileInfo(path).absolutePath();
    QDir().mkpath(dir);

    QJsonArray arr;
    for (const ConfigEntry &entry : m_entries) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), entry.id);
        obj.insert(QStringLiteral("name"), entry.name);
        obj.insert(QStringLiteral("country"), entry.country);
        obj.insert(QStringLiteral("bridgeId"), entry.bridgeId);
        obj.insert(QStringLiteral("raw"), entry.raw);
        arr.append(obj);
    }
    QJsonObject root;
    root.insert(QStringLiteral("activeId"), m_activeId);
    root.insert(QStringLiteral("configs"), arr);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

const QList<ConfigEntry> &ConfigStore::entries() const
{
    return m_entries;
}

int ConfigStore::count() const
{
    return m_entries.size();
}

bool ConfigStore::activeEntry(ConfigEntry *out) const
{
    const int idx = indexOf(m_activeId);
    if (idx < 0)
        return false;
    if (out)
        *out = m_entries.at(idx);
    return true;
}

QString ConfigStore::activeId() const
{
    return m_activeId;
}

const ConfigEntry *ConfigStore::entryById(const QString &id) const
{
    const int idx = indexOf(id);
    return idx >= 0 ? &m_entries.at(idx) : nullptr;
}

QString ConfigStore::addConfig(const QJsonObject &raw, const QString &name, const QString &country,
                               const QString &bridgeId, QString *error)
{
    if (!validateConfig(raw, error))
        return {};

    ConfigEntry entry;
    entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.raw = raw;
    entry.name = CountryData::stripFlagEmoji(name.trimmed());
    entry.country = country.trimmed().toUpper();
    entry.bridgeId = bridgeId.trimmed();
    if (entry.bridgeId != QStringLiteral("direct") && entry.bridgeId == entry.id)
        entry.bridgeId.clear();
    enrich(entry);
    if (entry.name.isEmpty())
        entry.name = deriveName(entry);
    if (entry.country.isEmpty())
        entry.country = CountryData::detectCountry(raw.value(QStringLiteral("remarks")).toString());
    if (entry.country.isEmpty())
        entry.country = CountryData::detectCountry(entry.name);

    m_entries.push_back(entry);
    const bool hadActive = indexOf(m_activeId) >= 0;
    if (!hadActive)
        m_activeId = entry.id;
    save();
    emit configsChanged();
    if (!hadActive)
        emit activeChanged();
    return entry.id;
}

bool ConfigStore::updateConfig(const QString &id, const QJsonObject &raw, const QString &name,
                               const QString &country, const QString &bridgeId, QString *error)
{
    const int idx = indexOf(id);
    if (idx < 0) {
        if (error)
            *error = QStringLiteral("Конфиг не найден");
        return false;
    }
    if (!validateConfig(raw, error))
        return false;

    ConfigEntry &entry = m_entries[idx];
    entry.raw = raw;
    entry.name = CountryData::stripFlagEmoji(name.trimmed());
    entry.country = country.trimmed().toUpper();
    entry.bridgeId = bridgeId.trimmed();
    if (entry.bridgeId == id || (entry.bridgeId != QStringLiteral("direct") && indexOf(entry.bridgeId) < 0))
        entry.bridgeId.clear();
    enrich(entry);
    if (entry.name.isEmpty())
        entry.name = deriveName(entry);
    if (entry.country.isEmpty())
        entry.country = CountryData::detectCountry(raw.value(QStringLiteral("remarks")).toString());
    if (entry.country.isEmpty())
        entry.country = CountryData::detectCountry(entry.name);
    save();
    emit configsChanged();
    return true;
}

bool ConfigStore::removeConfig(const QString &id)
{
    const int idx = indexOf(id);
    if (idx < 0)
        return false;
    m_entries.removeAt(idx);
    for (ConfigEntry &entry : m_entries) {
        if (entry.bridgeId == id)
            entry.bridgeId.clear();
    }
    if (m_activeId == id) {
        m_activeId = m_entries.isEmpty() ? QString() : m_entries.first().id;
        emit activeChanged();
    }
    save();
    emit configsChanged();
    return true;
}

bool ConfigStore::setActive(const QString &id)
{
    if (indexOf(id) < 0)
        return false;
    if (m_activeId == id)
        return true;
    m_activeId = id;
    save();
    emit activeChanged();
    return true;
}
