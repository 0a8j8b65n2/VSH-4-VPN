#include "CoreClient.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTimer>

CoreClient::CoreClient(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
{
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        m_outBuf.append(m_process->readAllStandardOutput());
        int newline = -1;
        while ((newline = m_outBuf.indexOf('\n')) >= 0) {
            const QByteArray line = m_outBuf.left(newline).trimmed();
            m_outBuf.remove(0, newline + 1);
            if (!line.isEmpty())
                handleLine(line);
        }
    });
    connect(m_process, &QProcess::readyReadStandardError, this, [this] {
        m_errBuf += QString::fromLocal8Bit(m_process->readAllStandardError());
        if (m_errBuf.size() > 8000)
            m_errBuf = m_errBuf.right(8000);
    });
    connect(m_process, &QProcess::started, this, [this] {
        m_ready = false;
        sendRaw(QStringLiteral("hello"), QJsonObject(),
                [this](bool ok, const QJsonObject &result, const QString &error) {
                    if (m_shuttingDown)
                        return;
                    if (!ok) {
                        failQueue(error);
                        failPending(error);
                        emit startFailed(error);
                        return;
                    }
                    const QString engine = result.value(QStringLiteral("engine")).toString();
                    const QString version = result.value(QStringLiteral("version")).toString();
                    m_info = engine + QStringLiteral(" · vshvpn-core ") + version;
                    m_ready = true;
                    emit ready(m_info);
                    flushQueue();
                },
                5000);
    });
    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus) { handleFinished(exitCode); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (m_shuttingDown)
            return;
        if (error == QProcess::FailedToStart) {
            m_ready = false;
            const QString message =
                QStringLiteral("Не удалось запустить vshvpn-core: ") + m_process->errorString();
            failPending(message);
            failQueue(message);
            emit startFailed(message);
        }
    });
}

CoreClient::~CoreClient()
{
    shutdown();
}

bool CoreClient::startProcess()
{
    if (m_process->state() != QProcess::NotRunning)
        return true;
    const QString path = resolvedPath();
    if (path.isEmpty()) {
        emit startFailed(QStringLiteral(
            "Ядро vshvpn-core не найдено. Укажите путь в настройках."));
        return false;
    }
    m_ready = false;
    m_outBuf.clear();
    m_errBuf.clear();
    m_process->start(path);
    return true;
}

void CoreClient::start()
{
    if (m_process->state() == QProcess::NotRunning)
        startProcess();
}

void CoreClient::stopProcess()
{
    if (m_process->state() == QProcess::NotRunning)
        return;
    m_process->closeWriteChannel();
    if (!m_process->waitForFinished(1800)) {
        m_process->terminate();
        if (!m_process->waitForFinished(1200)) {
            m_process->kill();
            m_process->waitForFinished(500);
        }
    }
}

void CoreClient::restartCore()
{
    m_shuttingDown = true;
    stopProcess();
    m_shuttingDown = false;
    m_ready = false;
    m_outBuf.clear();
    m_errBuf.clear();
    failPending(QStringLiteral("Ядро перезапущено"));
    failQueue(QStringLiteral("Ядро перезапущено"));
    startProcess();
}

void CoreClient::shutdown()
{
    if (m_shuttingDown)
        return;
    m_shuttingDown = true;
    if (m_process->state() == QProcess::Running && m_ready) {
        QJsonObject req;
        req.insert(QStringLiteral("id"), m_nextId++);
        req.insert(QStringLiteral("method"), QStringLiteral("shutdown"));
        m_process->write(QJsonDocument(req).toJson(QJsonDocument::Compact) + "\n");
        m_process->waitForBytesWritten(150);
    }
    stopProcess();
    m_pending.clear();
    m_queue.clear();
    m_ready = false;
    m_shuttingDown = false;
}

void CoreClient::setCorePath(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed == m_customPath)
        return;
    m_customPath = trimmed;
    restartCore();
}

QString CoreClient::configuredPath() const
{
    return m_customPath;
}

QString CoreClient::resolvedPath() const
{
    if (!m_customPath.isEmpty()) {
        const QFileInfo info(m_customPath);
        if (info.exists() && info.isFile() && info.isExecutable())
            return info.absoluteFilePath();
        return {};
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/vshvpn-core"),
        appDir + QStringLiteral("/../libexec/vshvpn/vshvpn-core"),
        appDir + QStringLiteral("/../lib/vshvpn/vshvpn-core"),
    };
    for (const QString &candidate : candidates) {
        const QFileInfo info(candidate);
        if (info.exists() && info.isFile() && info.isExecutable())
            return info.absoluteFilePath();
    }
    return QStandardPaths::findExecutable(QStringLiteral("vshvpn-core"));
}

bool CoreClient::isReady() const
{
    return m_ready;
}

QString CoreClient::coreInfo() const
{
    return m_info;
}

void CoreClient::sendRequest(const QString &method, const QJsonObject &params, Callback callback,
                             int timeoutMs)
{
    if (m_shuttingDown) {
        if (callback)
            callback(false, QJsonObject(), QStringLiteral("Ядро остановлено"));
        return;
    }
    if (m_ready && m_process->state() == QProcess::Running) {
        sendRaw(method, params, callback, timeoutMs);
        return;
    }
    m_queue.append({method, params, callback});
    if (m_process->state() == QProcess::NotRunning) {
        if (!startProcess()) {
            failQueue(QStringLiteral("Ядро vshvpn-core не найдено. Укажите путь в настройках."));
        }
    }
}

void CoreClient::sendRaw(const QString &method, const QJsonObject &params, Callback callback,
                         int timeoutMs)
{
    if (m_process->state() != QProcess::Running) {
        if (callback)
            callback(false, QJsonObject(), QStringLiteral("Ядро не запущено"));
        return;
    }
    const int id = m_nextId++;
    if (callback)
        m_pending.insert(id, callback);

    QJsonObject req;
    req.insert(QStringLiteral("id"), id);
    req.insert(QStringLiteral("method"), method);
    if (!params.isEmpty())
        req.insert(QStringLiteral("params"), params);
    m_process->write(QJsonDocument(req).toJson(QJsonDocument::Compact) + "\n");

    if (callback) {
        QTimer::singleShot(timeoutMs, this, [this, id] {
            if (!m_pending.contains(id))
                return;
            const Callback cb = m_pending.take(id);
            cb(false, QJsonObject(), QStringLiteral("Таймаут ожидания ответа ядра"));
        });
    }
}

void CoreClient::flushQueue()
{
    if (!m_ready)
        return;
    const QList<QueuedRequest> queue = m_queue;
    m_queue.clear();
    for (const QueuedRequest &req : queue) {
        sendRaw(req.method, req.params, req.callback,
                req.method == QStringLiteral("connect") ? 130000 : 8000);
    }
}

void CoreClient::failQueue(const QString &error)
{
    const QList<QueuedRequest> queue = m_queue;
    m_queue.clear();
    for (const QueuedRequest &req : queue) {
        if (req.callback)
            req.callback(false, QJsonObject(), error);
    }
}

void CoreClient::failPending(const QString &error)
{
    const QHash<int, Callback> pending = m_pending;
    m_pending.clear();
    for (const Callback &cb : pending) {
        if (cb)
            cb(false, QJsonObject(), error);
    }
}

void CoreClient::handleLine(const QByteArray &line)
{
    const QJsonDocument doc = QJsonDocument::fromJson(line);
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    const int id = obj.value(QStringLiteral("id")).toInt(-1);
    if (!m_pending.contains(id))
        return;
    const Callback cb = m_pending.take(id);
    if (!cb)
        return;
    if (obj.contains(QStringLiteral("error"))) {
        cb(false, QJsonObject(), obj.value(QStringLiteral("error")).toString());
    } else {
        cb(true, obj.value(QStringLiteral("result")).toObject(), QString());
    }
}

void CoreClient::handleFinished(int exitCode)
{
    if (m_shuttingDown)
        return;
    m_ready = false;
    QString detail = m_errBuf.trimmed();
    if (detail.size() > 900)
        detail = detail.right(900);
    QString message = QStringLiteral("Ядро завершилось (код %1)").arg(exitCode);
    if (!detail.isEmpty())
        message += QStringLiteral(": ") + detail;
    failPending(message);
    failQueue(message);
    emit crashed(message);
}

void CoreClient::connectConfig(const QJsonObject &config, bool systemVpn, const QJsonObject &bridge,
                               const QJsonArray &bridges, bool autoBridge, const QStringList &bypassDomains,
                               Callback callback)
{
    QJsonObject params;
    params.insert(QStringLiteral("config"), config);
    params.insert(QStringLiteral("system"), systemVpn);
    params.insert(QStringLiteral("auto_bridge"), autoBridge);
    if (!bridge.isEmpty())
        params.insert(QStringLiteral("bridge"), bridge);
    if (!bridges.isEmpty())
        params.insert(QStringLiteral("bridges"), bridges);
    if (!bypassDomains.isEmpty()) {
        QJsonArray bypass;
        for (const QString &d : bypassDomains) {
            const QString v = d.trimmed();
            if (!v.isEmpty())
                bypass.append(v);
        }
        if (!bypass.isEmpty())
            params.insert(QStringLiteral("bypass_domains"), bypass);
    }
    sendRequest(QStringLiteral("connect"), params, callback, 130000);
}

void CoreClient::disconnect(Callback callback)
{
    sendRequest(QStringLiteral("disconnect"), QJsonObject(), callback, 5000);
}

void CoreClient::requestTraffic(Callback callback)
{
    sendRequest(QStringLiteral("traffic"), QJsonObject(), callback, 3000);
}

void CoreClient::requestStatus(Callback callback)
{
    sendRequest(QStringLiteral("status"), QJsonObject(), callback, 3000);
}
