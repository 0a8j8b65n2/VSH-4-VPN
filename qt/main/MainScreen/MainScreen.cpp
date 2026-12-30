#include "MainScreen.h"

#include "Components/ConnectButton.h"
#include "Components/ServerCard.h"
#include "Components/TrafficCard.h"
#include "ConfigDialog.h"
#include "CoreClient.h"
#include "CountryData.h"
#include "SettingsDialog.h"
#include "Theme.h"
#include "VlessLink.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

MainScreen::MainScreen(QWidget *parent)
    : QWidget(parent)
{
    CountryData::init();
    QSettings settings;

    setObjectName(QStringLiteral("mainScreen"));
    setWindowTitle(QStringLiteral("VSH VPN"));
    setFixedSize(460, 760);
    setAcceptDrops(true);

    m_theme = Theme::normalize(settings.value(QStringLiteral("theme"), QStringLiteral("dark")).toString());
    systemVpn = settings.value(QStringLiteral("systemVpn"), true).toBool();
    Theme::apply(m_theme);

    m_store = new ConfigStore(this);
    m_store->load();

    m_core = new CoreClient(this);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(30, 24, 30, 28);
    root->setSpacing(0);

    auto *header = new QHBoxLayout;
    header->setSpacing(10);

    auto *logoMark = new QLabel(QStringLiteral("V"));
    logoMark->setObjectName(QStringLiteral("logoMark"));
    logoMark->setAlignment(Qt::AlignCenter);
    logoMark->setFixedSize(38, 38);

    auto *brandLayout = new QVBoxLayout;
    brandLayout->setSpacing(0);

    auto *brand = new QLabel(QStringLiteral("VSH VPN"));
    brand->setObjectName(QStringLiteral("brandName"));

    auto *subtitle = new QLabel(QStringLiteral("PRIVATE CONNECTION"));
    subtitle->setObjectName(QStringLiteral("brandSubtitle"));

    brandLayout->addWidget(brand);
    brandLayout->addWidget(subtitle);

    auto *menuButton = new QPushButton(QString::fromUtf8("⋯"));
    menuButton->setObjectName(QStringLiteral("menuButton"));
    menuButton->setFixedSize(40, 38);
    menuButton->setCursor(Qt::PointingHandCursor);
    menuButton->setToolTip(QStringLiteral("Настройки"));
    menuButton->setFocusPolicy(Qt::NoFocus);

    header->addWidget(logoMark);
    header->addLayout(brandLayout);
    header->addStretch();
    header->addWidget(menuButton);

    root->addLayout(header);
    root->addSpacing(48);

    auto *connectionArea = new QVBoxLayout;
    connectionArea->setAlignment(Qt::AlignHCenter);
    connectionArea->setSpacing(18);

    connectButton = new ConnectButton;
    connectButton->setFixedSize(190, 190);
    connectButton->setFocusPolicy(Qt::NoFocus);

    auto *statusRow = new QHBoxLayout;
    statusRow->setAlignment(Qt::AlignCenter);
    statusRow->setSpacing(8);

    statusDot = new QLabel;
    statusDot->setObjectName(QStringLiteral("statusDot"));
    statusDot->setFixedSize(8, 8);

    statusLabel = new QLabel(QStringLiteral("Не подключено"));
    statusLabel->setObjectName(QStringLiteral("statusLabel"));

    statusRow->addWidget(statusDot);
    statusRow->addWidget(statusLabel);

    statusHint = new QLabel;
    statusHint->setObjectName(QStringLiteral("mutedText"));
    statusHint->setAlignment(Qt::AlignCenter);

    connectionArea->addWidget(connectButton, 0, Qt::AlignHCenter);
    connectionArea->addLayout(statusRow);
    connectionArea->addWidget(statusHint);

    root->addLayout(connectionArea);
    root->addSpacing(42);

    auto *sectionHeader = new QHBoxLayout;
    auto *serverTitle = new QLabel(QStringLiteral("СЕРВЕР"));
    serverTitle->setObjectName(QStringLiteral("sectionTitle"));

    auto *changeButton = new QPushButton(QStringLiteral("Изменить"));
    changeButton->setObjectName(QStringLiteral("textButton"));
    changeButton->setCursor(Qt::PointingHandCursor);
    changeButton->setFocusPolicy(Qt::NoFocus);

    sectionHeader->addWidget(serverTitle);
    sectionHeader->addStretch();
    sectionHeader->addWidget(changeButton);

    root->addLayout(sectionHeader);
    root->addSpacing(12);

    serverCard = new ServerCard;
    root->addWidget(serverCard);

    root->addSpacing(24);

    auto *trafficHeader = new QLabel(QStringLiteral("ТРАФИК"));
    trafficHeader->setObjectName(QStringLiteral("sectionTitle"));
    root->addWidget(trafficHeader);
    root->addSpacing(12);

    auto *trafficLayout = new QHBoxLayout;
    trafficLayout->setSpacing(12);

    downloadCard = new TrafficCard(QString::fromUtf8("↓"), QStringLiteral("Получено"),
                                   QStringLiteral("0 B"), QStringLiteral("downloadCard"));
    uploadCard = new TrafficCard(QString::fromUtf8("↑"), QStringLiteral("Отправлено"),
                                 QStringLiteral("0 B"), QStringLiteral("uploadCard"));

    trafficLayout->addWidget(downloadCard);
    trafficLayout->addWidget(uploadCard);

    root->addLayout(trafficLayout);
    root->addStretch();

    auto *footer = new QLabel(QString::fromUtf8("VSH VPN  •  БЕЗОПАСНОЕ СОЕДИНЕНИЕ"));
    footer->setObjectName(QStringLiteral("footerText"));
    footer->setAlignment(Qt::AlignCenter);
    root->addWidget(footer);

    m_trafficTimer = new QTimer(this);
    m_trafficTimer->setInterval(1000);

    connect(m_trafficTimer, &QTimer::timeout, this, &MainScreen::pollTraffic);
    connect(connectButton, &QPushButton::clicked, this, &MainScreen::toggleConnection);
    connect(changeButton, &QPushButton::clicked, this, &MainScreen::openConfigDialog);
    connect(menuButton, &QPushButton::clicked, this, &MainScreen::openSettingsDialog);
    connect(serverCard, &ServerCard::clicked, this, &MainScreen::openConfigDialog);

    connect(m_store, &ConfigStore::configsChanged, this, &MainScreen::refreshServerCard);
    connect(m_store, &ConfigStore::activeChanged, this, &MainScreen::refreshServerCard);

    connect(m_core, &CoreClient::ready, this, [this](const QString &) {
        if (!connected && !connecting && statusHint->text().contains(QStringLiteral("Ядро")))
            setStatusHint(QStringLiteral("Ваше соединение не защищено"));
    });
    connect(m_core, &CoreClient::startFailed, this, [this](const QString &error) {
        if (!connected && !connecting) {
            if (m_store->count() == 0)
                setStatusHint(QStringLiteral("Ядро vshvpn-core не найдено — откройте настройки"));
            statusHint->setToolTip(error);
        }
    });
    connect(m_core, &CoreClient::crashed, this, &MainScreen::handleCoreCrash);

    connectButton->setLightTheme(m_theme == QStringLiteral("light"));
    refreshServerCard();
    resetDisconnected();

    const QString savedCorePath = settings.value(QStringLiteral("corePath")).toString();
    if (!savedCorePath.isEmpty())
        m_core->setCorePath(savedCorePath);
    else
        m_core->start();
}

MainScreen::~MainScreen()
{
    if (m_trafficTimer)
        m_trafficTimer->stop();
    if (m_core)
        m_core->shutdown();
}

void MainScreen::applyTheme(const QString &theme)
{
    m_theme = Theme::normalize(theme);
    Theme::apply(m_theme);
    QSettings().setValue(QStringLiteral("theme"), m_theme);
    connectButton->setLightTheme(m_theme == QStringLiteral("light"));
    repolish(statusDot);
    repolish(serverCard);
}

void MainScreen::repolish(QWidget *widget)
{
    if (!widget)
        return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

void MainScreen::setStatusHint(const QString &text)
{
    statusHint->setToolTip(text);
    statusHint->setText(statusHint->fontMetrics().elidedText(text, Qt::ElideRight, 400));
}

void MainScreen::refreshServerCard()
{
    if (!serverCard)
        return;
    ConfigEntry entry;
    if (m_store && m_store->activeEntry(&entry)) {
        QString title = entry.name;
        if (title.isEmpty())
            title = CountryData::nameForCode(entry.country);
        if (title.isEmpty())
            title = QStringLiteral("Сервер");
        const QString endpoint = entry.server.isEmpty() ? QStringLiteral("Адрес не указан") : entry.server;
        serverCard->setConfig(title, endpoint, entry.protocolLine(), entry.country);
        serverCard->setToolTip(entry.name);
    } else {
        serverCard->setConfig(QStringLiteral("Нет конфигурации"),
                              QStringLiteral("Нажмите, чтобы добавить JSON-конфиг"),
                              QString(), QString());
        serverCard->setToolTip(QString());
    }
    serverCard->setOnline(connected);
}

void MainScreen::resetDisconnected(const QString &hint)
{
    connected = false;
    connecting = false;
    m_connectedConfigId.clear();
    m_connectedBridgeId.clear();
    m_connectedRaw = QJsonObject();
    m_proxyInfo.clear();
    trafficInFlight = false;
    if (m_trafficTimer)
        m_trafficTimer->stop();

    statusLabel->setText(QStringLiteral("Не подключено"));
    setStatusHint(hint.isEmpty() ? QStringLiteral("Ваше соединение не защищено") : hint);
    statusDot->setProperty("connected", false);
    statusDot->setProperty("connecting", false);
    repolish(statusDot);
    connectButton->setConnected(false);
    if (serverCard)
        serverCard->setOnline(false);
    if (downloadCard)
        downloadCard->setValue(QStringLiteral("0 B"));
    if (uploadCard)
        uploadCard->setValue(QStringLiteral("0 B"));
}

void MainScreen::setConnectingUi()
{
    connecting = true;
    connected = false;
    m_proxyInfo.clear();
    trafficInFlight = false;
    m_trafficTimer->stop();

    statusLabel->setText(QStringLiteral("Подключение…"));
    setStatusHint(QStringLiteral("Запуск туннеля…"));
    statusDot->setProperty("connected", false);
    statusDot->setProperty("connecting", true);
    repolish(statusDot);
    connectButton->setConnected(false);
    serverCard->setOnline(false);
    downloadCard->setValue(QStringLiteral("0 B"));
    uploadCard->setValue(QStringLiteral("0 B"));
}

QString MainScreen::proxyInfo() const
{
    return m_proxyInfo;
}

void MainScreen::setConnectedUi(const QJsonObject &result)
{
    connecting = false;
    connected = true;

    const int mixedPort = result.value(QStringLiteral("mixed_port")).toInt(0);
    const int socksPort = result.value(QStringLiteral("socks_port")).toInt(0);
    const int httpPort = result.value(QStringLiteral("http_port")).toInt(0);
    const bool systemActive = result.value(QStringLiteral("system")).toBool(false);
    int localPort = socksPort;
    if (localPort <= 0)
        localPort = mixedPort;
    if (localPort <= 0)
        localPort = httpPort;
    if (systemActive) {
        const QString tun = result.value(QStringLiteral("tun")).toString(QStringLiteral("vshvpn0"));
        m_proxyInfo = QStringLiteral("Системный VPN · TUN %1 · прокси 127.0.0.1:%2")
                          .arg(tun).arg(localPort);
    } else if (mixedPort > 0) {
        m_proxyInfo = QStringLiteral("Прокси: 127.0.0.1:%1 (SOCKS5/HTTP)").arg(mixedPort);
    } else {
        QStringList parts;
        if (socksPort > 0)
            parts << QStringLiteral("SOCKS5 127.0.0.1:%1").arg(socksPort);
        if (httpPort > 0 && httpPort != socksPort)
            parts << QStringLiteral("HTTP 127.0.0.1:%1").arg(httpPort);
        m_proxyInfo = parts.isEmpty() ? QStringLiteral("Соединение установлено")
                                      : QStringLiteral("Прокси: ") + parts.join(QStringLiteral(" · "));
    }
    const QString bridgeServer = result.value(QStringLiteral("bridge_server")).toString();
    if (!bridgeServer.isEmpty())
        m_proxyInfo += QStringLiteral(" · мост ") + bridgeServer;
    const QString exitIp = result.value(QStringLiteral("exit_ip")).toString();
    if (!exitIp.isEmpty())
        m_proxyInfo += QStringLiteral(" · IP ") + exitIp;

    statusLabel->setText(QStringLiteral("Подключено"));
    setStatusHint(m_proxyInfo);
    statusDot->setProperty("connected", true);
    statusDot->setProperty("connecting", false);
    repolish(statusDot);
    connectButton->setConnected(true);
    serverCard->setOnline(true);
    refreshServerCard();

    downloadCard->setValue(QStringLiteral("0 B"));
    uploadCard->setValue(QStringLiteral("0 B"));
    m_trafficTimer->start();
    pollTraffic();
}

void MainScreen::startConnect(const ConfigEntry &entry)
{
    if (connecting)
        return;
    setConnectingUi();
    if (systemVpn)
        setStatusHint(QStringLiteral("Запуск системного VPN… подтвердите права администратора"));
    QJsonObject bridge;
    QJsonArray bridges;
    bool autoBridge = true;
    if (!entry.bridgeId.isEmpty()) {
        if (entry.bridgeId == QStringLiteral("direct")) {
            autoBridge = false;
        } else if (const ConfigEntry *bridgeEntry = m_store->entryById(entry.bridgeId)) {
            bridge = bridgeEntry->raw;
            autoBridge = false;
        }
    }
    if (autoBridge) {
        for (const ConfigEntry &other : m_store->entries()) {
            if (other.id != entry.id)
                bridges.append(other.raw);
        }
    }
    m_connectedConfigId = entry.id;
    m_connectedBridgeId = entry.bridgeId;
    m_connectedRaw = entry.raw;
    const QStringList bypass = QSettings().value(QStringLiteral("bypassDomains")).toStringList();
    m_core->connectConfig(entry.raw, systemVpn, bridge, bridges, autoBridge, bypass,
                          [this](bool ok, const QJsonObject &result, const QString &error) {
        if (!ok) {
            resetDisconnected(QStringLiteral("Ошибка подключения"));
            refreshServerCard();
            QMessageBox::warning(this, QStringLiteral("Ошибка подключения"), error);
            return;
        }
        setConnectedUi(result);
    });
}

void MainScreen::toggleConnection()
{
    if (connecting)
        return;
    if (connected) {
        statusLabel->setText(QStringLiteral("Отключение…"));
        m_core->disconnect([this](bool, const QJsonObject &, const QString &) {
            resetDisconnected();
            refreshServerCard();
        });
        return;
    }

    ConfigEntry active;
    if (!m_store->activeEntry(&active)) {
        openConfigDialog();
        if (m_store->activeEntry(&active) && !connected && !connecting)
            startConnect(active);
        return;
    }
    startConnect(active);
}

void MainScreen::openConfigDialog()
{
    ConfigDialog dialog(m_store, this);
    dialog.exec();
    refreshServerCard();

    ConfigEntry active;
    const bool hasActive = m_store->activeEntry(&active);
    if (connected || connecting) {
        const bool changed = !hasActive || active.id != m_connectedConfigId
                             || active.bridgeId != m_connectedBridgeId
                             || active.raw != m_connectedRaw;
        if (changed) {
            m_core->disconnect([](bool, const QJsonObject &, const QString &) {});
            resetDisconnected();
            refreshServerCard();
            if (hasActive)
                startConnect(active);
        }
    }
}

void MainScreen::openSettingsDialog()
{
    SettingsDialog dialog(m_core, m_theme, systemVpn, m_proxyInfo, this);
    connect(&dialog, &SettingsDialog::themeRequested, this, &MainScreen::applyTheme);
    dialog.exec();
    if (dialog.result() != QDialog::Accepted)
        return;

    const bool modeChanged = dialog.systemVpn() != systemVpn;
    if (modeChanged) {
        systemVpn = dialog.systemVpn();
        QSettings().setValue(QStringLiteral("systemVpn"), systemVpn);
    }

    const QString newPath = dialog.corePath();
    const bool pathChanged = newPath != m_core->configuredPath();
    QSettings().setValue(QStringLiteral("corePath"), newPath);
    const QStringList bypass = dialog.bypassDomains();
    const bool bypassChanged = bypass != QSettings().value(QStringLiteral("bypassDomains")).toStringList();
    QSettings().setValue(QStringLiteral("bypassDomains"), bypass);
    ConfigEntry active;
    const bool hasActive = m_store->activeEntry(&active);
    const bool wasConnected = connected || connecting;

    if (pathChanged) {
        if (wasConnected)
            resetDisconnected();
        m_core->setCorePath(newPath);
        refreshServerCard();
        if (wasConnected && hasActive)
            startConnect(active);
        return;
    }
    if ((modeChanged || bypassChanged) && wasConnected) {
        resetDisconnected();
        refreshServerCard();
        m_core->disconnect([](bool, const QJsonObject &, const QString &) {});
        if (hasActive)
            startConnect(active);
    }
}

void MainScreen::pollTraffic()
{
    if (!connected || trafficInFlight)
        return;
    trafficInFlight = true;
    m_core->requestTraffic([this](bool ok, const QJsonObject &result, const QString &) {
        trafficInFlight = false;
        if (!ok || !connected)
            return;
        if (!result.value(QStringLiteral("connected")).toBool(false)) {
            resetDisconnected(QStringLiteral("Соединение закрыто"));
            refreshServerCard();
            return;
        }
        updateTraffic(static_cast<qint64>(result.value(QStringLiteral("uplink")).toDouble()),
                      static_cast<qint64>(result.value(QStringLiteral("downlink")).toDouble()));
    });
}

void MainScreen::updateTraffic(qint64 up, qint64 down)
{
    uploadCard->setValue(formatBytes(up));
    downloadCard->setValue(formatBytes(down));
}

void MainScreen::handleCoreCrash(const QString &error)
{
    if (connected) {
        resetDisconnected(QStringLiteral("Соединение потеряно"));
        refreshServerCard();
        QMessageBox::warning(this, QStringLiteral("Соединение потеряно"), error);
    }
}

QString MainScreen::formatBytes(qint64 bytes)
{
    if (bytes < 0)
        bytes = 0;
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    static const char *units[] = {"KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = -1;
    while (value >= 1024.0 && unit < 3) {
        value /= 1024.0;
        ++unit;
    }
    return QString::number(value, 'f', 1) + QStringLiteral(" ") + QString::fromLatin1(units[unit]);
}

void MainScreen::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        for (const QUrl &url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                const QString path = url.toLocalFile();
                if (path.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)
                    || path.endsWith(QStringLiteral(".txt"), Qt::CaseInsensitive)) {
                    event->acceptProposedAction();
                    return;
                }
            }
        }
    }
    if (event->mimeData()->hasText()
        && event->mimeData()->text().contains(QStringLiteral("vless://"), Qt::CaseInsensitive)) {
        event->acceptProposedAction();
    }
}

void MainScreen::dropEvent(QDropEvent *event)
{
    int added = 0;
    QString firstError;
    auto addLinkText = [&](const QString &text) {
        const QStringList links = VlessLink::extractLinks(text);
        for (const QString &link : links) {
            QJsonObject raw;
            QString error;
            if (!VlessLink::parse(link, &raw, &error)) {
                if (firstError.isEmpty())
                    firstError = error;
                continue;
            }
            const QString id = m_store->addConfig(raw, QString(), QString(), QString(), &error);
            if (id.isEmpty()) {
                if (firstError.isEmpty())
                    firstError = error;
                continue;
            }
            ++added;
        }
    };

    if (event->mimeData()->hasUrls()) {
        for (const QUrl &url : event->mimeData()->urls()) {
            if (!url.isLocalFile())
                continue;
            const QString path = url.toLocalFile();
            if (!path.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)
                && !path.endsWith(QStringLiteral(".txt"), Qt::CaseInsensitive))
                continue;
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                if (firstError.isEmpty())
                    firstError = QStringLiteral("Не удалось открыть файл: ") + path;
                continue;
            }
            const QByteArray data = file.readAll();
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
            if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
                const QJsonObject raw = doc.object();
                QString error;
                if (!ConfigStore::validateConfig(raw, &error)) {
                    if (firstError.isEmpty())
                        firstError = error;
                    continue;
                }
                ConfigEntry temp;
                temp.raw = raw;
                ConfigStore::enrich(temp);
                QString name = ConfigStore::deriveName(temp);
                const QString country = CountryData::detectCountry(
                    raw.value(QStringLiteral("remarks")).toString());
                const QString id = m_store->addConfig(raw, name, country, QString(), &error);
                if (id.isEmpty()) {
                    if (firstError.isEmpty())
                        firstError = error;
                    continue;
                }
                ++added;
                continue;
            }
            const QStringList links = VlessLink::extractLinks(QString::fromUtf8(data));
            if (links.isEmpty()) {
                if (firstError.isEmpty())
                    firstError = QStringLiteral("В файле нет JSON-конфига или ссылок vless://: ") + path;
                continue;
            }
            addLinkText(QString::fromUtf8(data));
        }
    } else if (event->mimeData()->hasText()) {
        addLinkText(event->mimeData()->text());
    }

    if (added > 0) {
        refreshServerCard();
        event->acceptProposedAction();
    }
    if (!firstError.isEmpty())
        QMessageBox::warning(this, QStringLiteral("Ошибка"), firstError);
}
