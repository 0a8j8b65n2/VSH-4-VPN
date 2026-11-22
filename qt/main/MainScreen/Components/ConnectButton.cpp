#include "ConnectButton.h"

#include <QPainter>
#include <QPainterPath>

ConnectButton::ConnectButton(QWidget *parent)
    : QPushButton(parent)
{
    setObjectName("connectButton");
    setCursor(Qt::PointingHandCursor);
    setCheckable(false);
    setFocusPolicy(Qt::NoFocus);
}

void ConnectButton::setConnected(bool value)
{
    connected = value;
    update();
}

void ConnectButton::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF circleRect = QRectF(rect()).adjusted(5, 5, -5, -5);
    painter.setPen(Qt::NoPen);
    painter.setBrush(connected ? QColor("#123e66") : QColor("#102d55"));
    painter.drawEllipse(circleRect);

    QPen iconPen(QColor("#f4f7ff"), 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(iconPen);
    painter.setBrush(Qt::NoBrush);

    const QPointF center = circleRect.center();
    const qreal radius = circleRect.width() * 0.17;

    painter.drawArc(QRectF(center.x() - radius, center.y() - radius, radius * 2, radius * 2),
                    45 * 16, 270 * 16);
    painter.drawLine(QPointF(center.x(), center.y() - radius - 9),
                     QPointF(center.x(), center.y() + 2));
}
