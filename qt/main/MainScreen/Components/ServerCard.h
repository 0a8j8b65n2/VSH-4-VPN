#pragma once

#include <QFrame>

class QLabel;

class ServerCard final : public QFrame
{
    Q_OBJECT

public:
    explicit ServerCard(QWidget *parent = nullptr);
    void setServer(const QString &country, const QString &city);
    void setOnline(bool online);

private:
    QLabel *flagLabel;
    QLabel *countryLabel;
    QLabel *cityLabel;
    QLabel *pingLabel;
    QLabel *onlineLabel;
};
