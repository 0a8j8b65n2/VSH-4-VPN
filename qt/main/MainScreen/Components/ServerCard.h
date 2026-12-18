#pragma once

#include <QFrame>

class QLabel;
class QMouseEvent;

class ServerCard final : public QFrame
{
    Q_OBJECT

public:
    explicit ServerCard(QWidget *parent = nullptr);
    void setConfig(const QString &name, const QString &endpoint,
                   const QString &protocolLine, const QString &countryCode);
    void setOnline(bool online);

signals:
    void clicked();

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QLabel *flagLabel;
    QLabel *countryLabel;
    QLabel *cityLabel;
    QLabel *pingLabel;
    QLabel *onlineLabel;
};
