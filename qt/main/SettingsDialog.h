#pragma once

#include <QDialog>
#include <QString>

class CoreClient;
class QLabel;
class QLineEdit;
class QPushButton;
class QPlainTextEdit;

class SettingsDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(CoreClient *core, const QString &theme, bool systemVpn,
                            const QString &proxyInfo, QWidget *parent = nullptr);
    QString corePath() const;
    bool systemVpn() const;
    QStringList bypassDomains() const;

signals:
    void themeRequested(const QString &theme);

private:
    void updateCoreStatus();

    CoreClient *m_core;
    QLineEdit *m_pathEdit;
    QLabel *m_coreStatus;
    QPushButton *m_systemButton;
    QPushButton *m_localButton;
    QPlainTextEdit *m_bypassEdit;
    bool m_systemVpn;
};
