#include "ConnectButton.h"

#include <QPainter>
#include <QPainterPath>

ConnectButton::ConnectButton(QWidget *parent)
    : QPushButton(parent)
{
    setObjectName(QStringLiteral("connectButton"));
    setCursor(Qt::PointingHandCursor);
    setCheckable(false);
    setFocusPolicy(Qt::NoFocus);
}

void ConnectButton::setConnected(bool value)
{
    connected = value;
    update();
}

void ConnectButton::setLightTheme(bool light)
{
    lightTheme = light;
    update();
}

void ConnectButton::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF circleRect = QRectF(rect()).adjusted(5, 5, -5, -5);
    painter.setPen(Qt::NoPen);

    QColor fill;
    QColor iconColor;
    if (lightTheme) {
        fill = connected ? QColor(QStringLiteral("#3864ef")) : QColor(QStringLiteral("#dfe8ff"));
        iconColor = connected ? QColor(QStringLiteral("#ffffff")) : QColor(QStringLiteral("#3864ef"));
    } else {
        fill = connected ? QColor(QStringLiteral("#123e66")) : QColor(QStringLiteral("#102d55"));
        iconColor = QColor(QStringLiteral("#f4f7ff"));
    }
    painter.setBrush(fill);
    painter.drawEllipse(circleRect);

    QPen iconPen(iconColor, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(iconPen);
    painter.setBrush(Qt::NoBrush);

    const QPointF center = circleRect.center();
    const qreal radius = circleRect.width() * 0.17;

    painter.drawArc(QRectF(center.x() - radius, center.y() - radius, radius * 2, radius * 2),
                    45 * 16, 270 * 16);
    painter.drawLine(QPointF(center.x(), center.y() - radius - 9),
                     QPointF(center.x(), center.y() + 2));
}
