#include "ServerCard.h"

#include "CountryData.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QStyle>
#include <QVBoxLayout>

ServerCard::ServerCard(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("serverCard"));
    setMinimumHeight(82);
    setCursor(Qt::PointingHandCursor);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 13, 16, 13);
    layout->setSpacing(13);

    flagLabel = new QLabel;
    flagLabel->setObjectName(QStringLiteral("serverFlag"));
    flagLabel->setFixedSize(42, 42);
    flagLabel->setAlignment(Qt::AlignCenter);

    auto *textLayout = new QVBoxLayout;
    textLayout->setSpacing(3);

    countryLabel = new QLabel;
    countryLabel->setObjectName(QStringLiteral("serverCountry"));

    cityLabel = new QLabel;
    cityLabel->setObjectName(QStringLiteral("mutedText"));

    textLayout->addWidget(countryLabel);
    textLayout->addWidget(cityLabel);

    auto *rightLayout = new QVBoxLayout;
    rightLayout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    rightLayout->setSpacing(4);

    onlineLabel = new QLabel(QStringLiteral("ГОТОВ"));
    onlineLabel->setObjectName(QStringLiteral("serverReady"));
    onlineLabel->setAlignment(Qt::AlignRight);

    pingLabel = new QLabel;
    pingLabel->setObjectName(QStringLiteral("mutedText"));
    pingLabel->setAlignment(Qt::AlignRight);

    rightLayout->addWidget(onlineLabel);
    rightLayout->addWidget(pingLabel);

    layout->addWidget(flagLabel);
    layout->addLayout(textLayout);
    layout->addStretch();
    layout->addLayout(rightLayout);
}

void ServerCard::setConfig(const QString &name, const QString &endpoint,
                           const QString &protocolLine, const QString &countryCode)
{
    flagLabel->setPixmap(CountryData::flagPixmap(countryCode, QSize(32, 24)));
    countryLabel->setText(name);
    countryLabel->setToolTip(name);
    cityLabel->setText(endpoint);
    cityLabel->setToolTip(endpoint);
    pingLabel->setText(protocolLine);
    pingLabel->setToolTip(protocolLine);
}

void ServerCard::setOnline(bool online)
{
    onlineLabel->setText(online ? QStringLiteral("АКТИВЕН") : QStringLiteral("ГОТОВ"));
    onlineLabel->setProperty("online", online);
    onlineLabel->style()->unpolish(onlineLabel);
    onlineLabel->style()->polish(onlineLabel);
}

void ServerCard::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && rect().contains(event->pos()))
        emit clicked();
    QFrame::mouseReleaseEvent(event);
}
