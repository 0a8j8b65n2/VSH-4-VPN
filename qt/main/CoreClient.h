#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <functional>

class CoreClient final : public QObject
{
    Q_OBJECT

public:
    using Callback = std::function<void(bool ok, const QJsonObject &result, const QString &error)>;

    explicit CoreClient(QObject *parent = nullptr);
    ~CoreClient() override;

    void start();
    void shutdown();
    void setCorePath(const QString &path);
    QString configuredPath() const;
    QString resolvedPath() const;
    bool isReady() const;
    QString coreInfo() const;

    void connectConfig(const QJsonObject &config, bool systemVpn, const QJsonObject &bridge,
                       const QJsonArray &bridges, bool autoBridge, const QStringList &bypassDomains,
                       Callback callback);
    void disconnect(Callback callback = nullptr);
    void requestTraffic(Callback callback);
    void requestStatus(Callback callback);

signals:
    void ready(const QString &info);
    void startFailed(const QString &error);
    void crashed(const QString &error);

private:
    struct QueuedRequest {
        QString method;
        QJsonObject params;
        Callback callback;
    };

    bool startProcess();
    void restartCore();
    void sendRequest(const QString &method, const QJsonObject &params, Callback callback,
                     int timeoutMs = 5000);
    void sendRaw(const QString &method, const QJsonObject &params, Callback callback,
                 int timeoutMs);
    void flushQueue();
    void failQueue(const QString &error);
    void failPending(const QString &error);
    void handleLine(const QByteArray &line);
    void handleFinished(int exitCode);
    void stopProcess();

    QProcess *m_process;
    QString m_customPath;
    QString m_info;
    bool m_ready = false;
    bool m_shuttingDown = false;
    int m_nextId = 1;
    QByteArray m_outBuf;
    QString m_errBuf;
    QHash<int, Callback> m_pending;
    QList<QueuedRequest> m_queue;
};
