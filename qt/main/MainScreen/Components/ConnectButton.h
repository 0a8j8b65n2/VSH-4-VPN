#pragma once

#include <QPushButton>

class ConnectButton final : public QPushButton
{
    Q_OBJECT

public:
    explicit ConnectButton(QWidget *parent = nullptr);
    void setConnected(bool connected);
    void setLightTheme(bool light);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    bool connected = false;
    bool lightTheme = false;
};
