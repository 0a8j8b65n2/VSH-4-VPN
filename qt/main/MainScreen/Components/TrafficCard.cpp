#include "TrafficCard.h"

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
    iconLabel->setObjectName("trafficIcon");

    auto *titleLabel = new QLabel(title);
    titleLabel->setObjectName("mutedText");

    topRow->addWidget(iconLabel);
    topRow->addWidget(titleLabel);
    topRow->addStretch();

    auto *valueLabel = new QLabel(value);
    valueLabel->setObjectName("trafficValue");

    auto *unitLabel = new QLabel("За текущий сеанс");
    unitLabel->setObjectName("tinyMutedText");

    layout->addLayout(topRow);
    layout->addWidget(valueLabel);
    layout->addWidget(unitLabel);
}
