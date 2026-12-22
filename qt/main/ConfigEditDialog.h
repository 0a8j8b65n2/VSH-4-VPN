#pragma once

#include "ConfigStore.h"

#include <QDialog>
#include <QJsonObject>
#include <QString>

class QComboBox;
class QLineEdit;
class QPlainTextEdit;

class ConfigEditDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit ConfigEditDialog(const QJsonObject &initialRaw, const QString &name,
                              const QString &country, bool editMode,
                              const QString &bridgeId = QString(),
                              const QList<ConfigEntry> *allEntries = nullptr,
                              const QString &selfId = QString(),
                              QWidget *parent = nullptr);

    QString configName() const;
    QString countryCode() const;
    QString bridgeId() const;
    QJsonObject rawConfig() const;

protected:
    void accept() override;

private:
    QLineEdit *m_nameEdit;
    QComboBox *m_countryCombo;
    QComboBox *m_bridgeCombo;
    QPlainTextEdit *m_jsonEdit;
    QJsonObject m_result;
};
