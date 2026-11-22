#include "MainScreen.h"

#include "Components/ConnectButton.h"
#include "Components/ServerCard.h"
#include "Components/TrafficCard.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QPushButton>
#include <QVBoxLayout>

MainScreen::MainScreen(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("mainScreen");
    setWindowTitle("VSH VPN");
    setFixedSize(460, 760);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(30, 24, 30, 28);
    root->setSpacing(0);

    auto *header = new QHBoxLayout;
    header->setSpacing(10);

    auto *logoMark = new QLabel("V");
    logoMark->setObjectName("logoMark");
    logoMark->setAlignment(Qt::AlignCenter);
    logoMark->setFixedSize(38, 38);

    auto *brandLayout = new QVBoxLayout;
    brandLayout->setSpacing(0);

    auto *brand = new QLabel("VSH VPN");
    brand->setObjectName("brandName");

    auto *subtitle = new QLabel("PRIVATE CONNECTION");
    subtitle->setObjectName("brandSubtitle");

    brandLayout->addWidget(brand);
    brandLayout->addWidget(subtitle);

    auto *menuButton = new QPushButton(QString::fromUtf8("⋯"));
    menuButton->setObjectName("menuButton");
    menuButton->setFixedSize(40, 38);
    menuButton->setCursor(Qt::PointingHandCursor);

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

    auto *statusRow = new QHBoxLayout;
    statusRow->setAlignment(Qt::AlignCenter);
    statusRow->setSpacing(8);

    statusDot = new QLabel;
    statusDot->setObjectName("statusDot");
    statusDot->setFixedSize(8, 8);

    statusLabel = new QLabel("Не подключено");
    statusLabel->setObjectName("statusLabel");

    statusRow->addWidget(statusDot);
    statusRow->addWidget(statusLabel);

    auto *statusHint = new QLabel("Ваше соединение не защищено");
    statusHint->setObjectName("mutedText");
    statusHint->setAlignment(Qt::AlignCenter);

    connectionArea->addWidget(connectButton, 0, Qt::AlignHCenter);
    connectionArea->addLayout(statusRow);
    connectionArea->addWidget(statusHint);

    root->addLayout(connectionArea);
    root->addSpacing(42);

    auto *sectionHeader = new QHBoxLayout;
    auto *serverTitle = new QLabel("СЕРВЕР");
    serverTitle->setObjectName("sectionTitle");

    auto *changeButton = new QPushButton("Изменить");
    changeButton->setObjectName("textButton");
    changeButton->setCursor(Qt::PointingHandCursor);

    sectionHeader->addWidget(serverTitle);
    sectionHeader->addStretch();
    sectionHeader->addWidget(changeButton);

    root->addLayout(sectionHeader);
    root->addSpacing(12);

    serverCard = new ServerCard;
    root->addWidget(serverCard);

    root->addSpacing(24);

    auto *trafficHeader = new QLabel("ТРАФИК");
    trafficHeader->setObjectName("sectionTitle");
    root->addWidget(trafficHeader);
    root->addSpacing(12);

    auto *trafficLayout = new QHBoxLayout;
    trafficLayout->setSpacing(12);

    downloadCard = new TrafficCard("↓", "Получено", "0 B", "downloadCard");
    uploadCard = new TrafficCard("↑", "Отправлено", "0 B", "uploadCard");

    trafficLayout->addWidget(downloadCard);
    trafficLayout->addWidget(uploadCard);

    root->addLayout(trafficLayout);
    root->addStretch();

    auto *footer = new QLabel("VSH VPN  •  БЕЗОПАСНОЕ СОЕДИНЕНИЕ");
    footer->setObjectName("footerText");
    footer->setAlignment(Qt::AlignCenter);
    root->addWidget(footer);

    connect(connectButton, &QPushButton::clicked, this, [this] {
        setConnectionState(!connected);
    });

    connect(changeButton, &QPushButton::clicked, this, [this] {
        serverCard->setServer("Германия", "Франкфурт");
    });

    connect(menuButton, &QPushButton::clicked, this, [this] {
        statusLabel->setText("Настройки скоро появятся");
    });
}

void MainScreen::setConnectionState(bool isConnected)
{
    connected = isConnected;

    if (connected) {
        statusLabel->setText("Подключено");
        statusDot->setProperty("connected", true);
        connectButton->setConnected(true);
        serverCard->setOnline(true);
    } else {
        statusLabel->setText("Не подключено");
        statusDot->setProperty("connected", false);
        connectButton->setConnected(false);
        serverCard->setOnline(false);
    }

    statusDot->style()->unpolish(statusDot);
    statusDot->style()->polish(statusDot);
}
