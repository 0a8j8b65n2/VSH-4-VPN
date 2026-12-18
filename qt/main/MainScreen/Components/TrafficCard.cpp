#include "TrafficCard.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

TrafficCard::TrafficCard(const QString &icon, const QString &title, const QString &value,
                         const QString &objectName, QWidget *parent)
    : QFrame(parent)
{
    setObjectName(objectName);
    setMinimumHeight(116);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(7);

    auto *topRow = new QHBoxLayout;
    auto *iconLabel = new QLabel(icon);
    iconLabel->setObjectName(QStringLiteral("trafficIcon"));

    auto *titleLabel = new QLabel(title);
    titleLabel->setObjectName(QStringLiteral("mutedText"));

    topRow->addWidget(iconLabel);
    topRow->addWidget(titleLabel);
    topRow->addStretch();

    m_valueLabel = new QLabel(value);
    m_valueLabel->setObjectName(QStringLiteral("trafficValue"));

    auto *unitLabel = new QLabel(QStringLiteral("За текущий сеанс"));
    unitLabel->setObjectName(QStringLiteral("tinyMutedText"));

    layout->addLayout(topRow);
    layout->addWidget(m_valueLabel);
    layout->addWidget(unitLabel);
}

void TrafficCard::setValue(const QString &value)
{
    m_valueLabel->setText(value);
}
