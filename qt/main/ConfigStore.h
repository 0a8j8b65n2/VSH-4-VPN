#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

struct ConfigEntry {
    QString id;
    QString name;
    QString country;
    QString server;
    QString protocol;
    QString network;
    QString security;
    QString bridgeId;
    QJsonObject raw;

    QString protocolLine() const;
};

class ConfigStore final : public QObject
{
    Q_OBJECT

public:
    explicit ConfigStore(QObject *parent = nullptr);

    void load();
    bool save() const;

    const QList<ConfigEntry> &entries() const;
    int count() const;
    bool activeEntry(ConfigEntry *out) const;
    QString activeId() const;
    const ConfigEntry *entryById(const QString &id) const;

    static bool validateConfig(const QJsonObject &raw, QString *error = nullptr);
    static QString deriveName(const ConfigEntry &entry);

    QString addConfig(const QJsonObject &raw, const QString &name, const QString &country,
                      const QString &bridgeId = QString(), QString *error = nullptr);
    bool updateConfig(const QString &id, const QJsonObject &raw, const QString &name,
                      const QString &country, const QString &bridgeId = QString(),
                      QString *error = nullptr);
    bool removeConfig(const QString &id);
    bool setActive(const QString &id);

    static void enrich(ConfigEntry &entry);

signals:
    void configsChanged();
    void activeChanged();

private:
    QString filePath() const;
    int indexOf(const QString &id) const;

    QList<ConfigEntry> m_entries;
    QString m_activeId;
};
