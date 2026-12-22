#pragma once

#include "ConfigStore.h"

#include <QJsonObject>
#include <QWidget>

class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QPushButton;
class QTimer;
class ConnectButton;
class CoreClient;
class ServerCard;
class TrafficCard;

class MainScreen final : public QWidget
{
    Q_OBJECT

public:
    explicit MainScreen(QWidget *parent = nullptr);
    ~MainScreen() override;

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void applyTheme(const QString &theme);
    void refreshServerCard();
    void openConfigDialog();
    void openSettingsDialog();
    void toggleConnection();
    void startConnect(const ConfigEntry &entry);
    void resetDisconnected(const QString &hint = QString());
    void setConnectingUi();
    void setConnectedUi(const QJsonObject &result);
    void pollTraffic();
    void updateTraffic(qint64 up, qint64 down);
    void handleCoreCrash(const QString &error);
    void setStatusHint(const QString &text);
    void repolish(QWidget *widget);
    QString proxyInfo() const;
    static QString formatBytes(qint64 bytes);

    ConfigStore *m_store;
    CoreClient *m_core;
    QTimer *m_trafficTimer;
    QLabel *statusLabel;
    QLabel *statusDot;
    QLabel *statusHint;
    ConnectButton *connectButton;
    ServerCard *serverCard;
    TrafficCard *downloadCard;
    TrafficCard *uploadCard;
    QString m_theme;
    QString m_proxyInfo;
    QString m_connectedConfigId;
    QString m_connectedBridgeId;
    QJsonObject m_connectedRaw;
    bool connected = false;
    bool connecting = false;
    bool trafficInFlight = false;
    bool systemVpn = true;
};
