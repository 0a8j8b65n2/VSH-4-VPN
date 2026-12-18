#pragma once

#include <QDialog>

class ConfigStore;
class QListWidget;
class QPushButton;

class ConfigDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit ConfigDialog(ConfigStore *store, QWidget *parent = nullptr);

private:
    void reloadList(const QString &selectId = QString());
    void updateButtons();
    void addFromFile();
    void addFromPaste();
    void editSelected();
    void deleteSelected();
    void selectActive();
    QString selectedId() const;

    ConfigStore *m_store;
    QListWidget *m_list;
    QPushButton *m_selectButton;
    QPushButton *m_editButton;
    QPushButton *m_deleteButton;
};
