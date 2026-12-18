#pragma once

#include <QFrame>

class QLabel;

class TrafficCard final : public QFrame
{
    Q_OBJECT

public:
    TrafficCard(const QString &icon, const QString &title, const QString &value,
                const QString &objectName, QWidget *parent = nullptr);
    void setValue(const QString &value);

private:
    QLabel *m_valueLabel;
};
