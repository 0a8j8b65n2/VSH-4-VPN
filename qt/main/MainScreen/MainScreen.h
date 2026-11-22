#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class ConnectButton;
class ServerCard;
class TrafficCard;

class MainScreen final : public QWidget
{
    Q_OBJECT

public:
    explicit MainScreen(QWidget *parent = nullptr);

private:
    void setConnectionState(bool connected);

    QLabel *statusLabel;
    QLabel *statusDot;
    ConnectButton *connectButton;
    ServerCard *serverCard;
    TrafficCard *downloadCard;
    TrafficCard *uploadCard;
    bool connected = false;
};
