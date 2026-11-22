#include "ServerCard.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QVBoxLayout>

ServerCard::ServerCard(QWidget *parent)
    : QFrame(parent)
{
    setObjectName("serverCard");
    setMinimumHeight(82);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 13, 16, 13);
    layout->setSpacing(13);

    flagLabel = new QLabel("🇩🇪");
    flagLabel->setObjectName("serverFlag");
    flagLabel->setFixedSize(42, 42);
    flagLabel->setAlignment(Qt::AlignCenter);

    auto *textLayout = new QVBoxLayout;
    textLayout->setSpacing(3);

    countryLabel = new QLabel("Германия");
    countryLabel->setObjectName("serverCountry");

    cityLabel = new QLabel("Франкфурт");
    cityLabel->setObjectName("mutedText");

    textLayout->addWidget(countryLabel);
    textLayout->addWidget(cityLabel);

    auto *rightLayout = new QVBoxLayout;
    rightLayout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    rightLayout->setSpacing(4);

    onlineLabel = new QLabel("ГОТОВ");
    onlineLabel->setObjectName("serverReady");
    onlineLabel->setAlignment(Qt::AlignRight);

    pingLabel = new QLabel("— ms");
    pingLabel->setObjectName("mutedText");
    pingLabel->setAlignment(Qt::AlignRight);

    rightLayout->addWidget(onlineLabel);
    rightLayout->addWidget(pingLabel);

    layout->addWidget(flagLabel);
    layout->addLayout(textLayout);
    layout->addStretch();
    layout->addLayout(rightLayout);
}

void ServerCard::setServer(const QString &country, const QString &city)
{
    countryLabel->setText(country);
    cityLabel->setText(city);

    if (country == "Германия")
        flagLabel->setText("🇩🇪");
    else if (country == "Франция")
        flagLabel->setText("🇫🇷");
    else
        flagLabel->setText("🌐");
}

void ServerCard::setOnline(bool online)
{
    onlineLabel->setText(online ? "АКТИВЕН" : "ГОТОВ");
    onlineLabel->setProperty("online", online);
    onlineLabel->style()->unpolish(onlineLabel);
    onlineLabel->style()->polish(onlineLabel);
}
