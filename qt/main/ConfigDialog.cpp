#include "ConfigDialog.h"

#include "ConfigEditDialog.h"
#include "ConfigStore.h"
#include "CountryData.h"
#include "VlessLink.h"

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

ConfigDialog::ConfigDialog(ConfigStore *store, QWidget *parent)
    : QDialog(parent)
    , m_store(store)
{
    setWindowTitle(QStringLiteral("Конфигурации"));
    resize(580, 560);
    setModal(true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 22);
    root->setSpacing(12);

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    auto *title = new QLabel(QStringLiteral("КОНФИГУРАЦИИ"));
    title->setObjectName(QStringLiteral("sectionTitle"));
    auto *addFileButton = new QPushButton(QStringLiteral("Добавить файл"));
    auto *pasteButton = new QPushButton(QStringLiteral("Вставить JSON / vless"));
    header->addWidget(title);
    header->addStretch();
    header->addWidget(addFileButton);
    header->addWidget(pasteButton);

    auto *hint = new QLabel(QStringLiteral(
        "JSON-конфиги Xray или ссылки vless://. Можно вставить несколько ключей сразу, "
        "загрузить файл или перетащить его в окно."));
    hint->setObjectName(QStringLiteral("dialogHint"));
    hint->setWordWrap(true);

    m_list = new QListWidget;
    m_list->setObjectName(QStringLiteral("configList"));
    m_list->setIconSize(QSize(32, 24));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);

    auto *bottom = new QHBoxLayout;
    bottom->setSpacing(10);
    m_deleteButton = new QPushButton(QStringLiteral("Удалить"));
    m_deleteButton->setObjectName(QStringLiteral("dangerButton"));
    auto *closeButton = new QPushButton(QStringLiteral("Закрыть"));
    m_editButton = new QPushButton(QStringLiteral("Изменить"));
    m_selectButton = new QPushButton(QStringLiteral("Выбрать"));
    m_selectButton->setObjectName(QStringLiteral("primaryButton"));
    bottom->addWidget(m_deleteButton);
    bottom->addStretch();
    bottom->addWidget(closeButton);
    bottom->addWidget(m_editButton);
    bottom->addWidget(m_selectButton);

    root->addLayout(header);
    root->addWidget(hint);
    root->addWidget(m_list, 1);
    root->addLayout(bottom);

    connect(addFileButton, &QPushButton::clicked, this, &ConfigDialog::addFromFile);
    connect(pasteButton, &QPushButton::clicked, this, &ConfigDialog::addFromPaste);
    connect(m_editButton, &QPushButton::clicked, this, &ConfigDialog::editSelected);
    connect(m_deleteButton, &QPushButton::clicked, this, &ConfigDialog::deleteSelected);
    connect(m_selectButton, &QPushButton::clicked, this, &ConfigDialog::selectActive);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_list, &QListWidget::itemSelectionChanged, this, &ConfigDialog::updateButtons);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) {
        selectActive();
    });

    reloadList();
}

void ConfigDialog::reloadList(const QString &selectId)
{
    const QString target = selectId.isEmpty() ? m_store->activeId() : selectId;
    m_list->blockSignals(true);
    m_list->clear();
    int targetRow = -1;
    const auto &entries = m_store->entries();
    for (int i = 0; i < entries.size(); ++i) {
        const ConfigEntry &entry = entries.at(i);
        const bool active = entry.id == m_store->activeId();
        QString subtitle = entry.server;
        const QString proto = entry.protocolLine();
        if (!proto.isEmpty())
            subtitle += (subtitle.isEmpty() ? QString() : QStringLiteral(" · ")) + proto;
        if (entry.bridgeId == QStringLiteral("direct")) {
            subtitle += QStringLiteral(" · напрямую");
        } else if (!entry.bridgeId.isEmpty()) {
            if (const ConfigEntry *bridge = m_store->entryById(entry.bridgeId))
                subtitle += QStringLiteral(" · мост: ") + bridge->name;
        } else if (m_store->count() > 1) {
            subtitle += QStringLiteral(" · мост: авто");
        }
        if (subtitle.isEmpty())
            subtitle = QStringLiteral("Нет данных о сервере");
        auto *item = new QListWidgetItem;
        item->setText((active ? QStringLiteral("● ") : QString()) + entry.name
                      + QStringLiteral("\n") + subtitle);
        item->setIcon(CountryData::flagIcon(entry.country));
        item->setData(Qt::UserRole, entry.id);
        item->setSizeHint(QSize(0, 62));
        m_list->addItem(item);
        if (entry.id == target)
            targetRow = i;
    }
    if (targetRow < 0 && m_list->count() > 0)
        targetRow = 0;
    if (targetRow >= 0)
        m_list->setCurrentRow(targetRow);
    m_list->blockSignals(false);
    updateButtons();
}

void ConfigDialog::updateButtons()
{
    const bool hasSelection = !selectedId().isEmpty();
    m_editButton->setEnabled(hasSelection);
    m_deleteButton->setEnabled(hasSelection);
    m_selectButton->setEnabled(hasSelection);
}

QString ConfigDialog::selectedId() const
{
    if (!m_list->currentItem())
        return {};
    return m_list->currentItem()->data(Qt::UserRole).toString();
}

void ConfigDialog::importLinks(const QStringList &links)
{
    QString lastId;
    QStringList errors;
    for (const QString &link : links) {
        QJsonObject raw;
        QString error;
        if (!VlessLink::parse(link, &raw, &error)) {
            errors << error;
            continue;
        }
        const QString id = m_store->addConfig(raw, QString(), QString(), QString(), &error);
        if (id.isEmpty()) {
            errors << error;
            continue;
        }
        lastId = id;
    }
    if (!lastId.isEmpty())
        reloadList(lastId);
    if (!errors.isEmpty())
        QMessageBox::warning(this, QStringLiteral("Ошибка"), errors.join(QStringLiteral("\n")));
}

void ConfigDialog::addFromFile()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Выберите конфиги или файлы с ключами"), dir,
        QStringLiteral("Конфиги и ключи (*.json *.txt);;JSON конфиги (*.json);;Текстовые ключи (*.txt);;Все файлы (*)"));
    QString lastId;
    for (const QString &path : files) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, QStringLiteral("Ошибка"),
                                 QStringLiteral("Не удалось открыть файл: ") + path);
            continue;
        }
        const QByteArray data = file.readAll();
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
        if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
            const QJsonObject raw = doc.object();
            QString error;
            if (!ConfigStore::validateConfig(raw, &error)) {
                QMessageBox::warning(this, QStringLiteral("Ошибка"),
                                     path + QStringLiteral("\n") + error);
                continue;
            }
            ConfigEditDialog dlg(raw, QString(), QString(), false, QString(),
                                 &m_store->entries(), QString(), this);
            if (dlg.exec() != QDialog::Accepted)
                continue;
            const QString id = m_store->addConfig(dlg.rawConfig(), dlg.configName(),
                                                  dlg.countryCode(), dlg.bridgeId(), &error);
            if (id.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Ошибка"), error);
                continue;
            }
            lastId = id;
            continue;
        }
        const QStringList links = VlessLink::extractLinks(QString::fromUtf8(data));
        if (links.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Ошибка"),
                                 QStringLiteral("В файле нет JSON-конфига или ссылок vless://: ") + path);
            continue;
        }
        for (const QString &link : links) {
            QJsonObject raw;
            QString error;
            if (!VlessLink::parse(link, &raw, &error)) {
                QMessageBox::warning(this, QStringLiteral("Ошибка"), path + QStringLiteral("\n") + error);
                continue;
            }
            const QString id = m_store->addConfig(raw, QString(), QString(), QString(), &error);
            if (id.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Ошибка"), error);
                continue;
            }
            lastId = id;
        }
    }
    if (!lastId.isEmpty())
        reloadList(lastId);
}

void ConfigDialog::addFromPaste()
{
    const QString clip = QApplication::clipboard()->text().trimmed();
    const QStringList links = VlessLink::extractLinks(clip);
    if (!links.isEmpty()) {
        importLinks(links);
        return;
    }
    QJsonObject initial;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(clip.toUtf8(), &parseError);
    if (parseError.error == QJsonParseError::NoError && doc.isObject())
        initial = doc.object();
    ConfigEditDialog dlg(initial, QString(), QString(), false, QString(),
                         &m_store->entries(), QString(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QString error;
    const QString id = m_store->addConfig(dlg.rawConfig(), dlg.configName(),
                                          dlg.countryCode(), dlg.bridgeId(), &error);
    if (id.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"), error);
        return;
    }
    reloadList(id);
}

void ConfigDialog::editSelected()
{
    const QString id = selectedId();
    const ConfigEntry *entry = m_store->entryById(id);
    if (!entry)
        return;
    ConfigEditDialog dlg(entry->raw, entry->name, entry->country, true, entry->bridgeId,
                         &m_store->entries(), id, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QString error;
    if (!m_store->updateConfig(id, dlg.rawConfig(), dlg.configName(), dlg.countryCode(),
                               dlg.bridgeId(), &error)) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"), error);
        return;
    }
    reloadList(id);
}

void ConfigDialog::deleteSelected()
{
    const QString id = selectedId();
    if (id.isEmpty())
        return;
    const ConfigEntry *entry = m_store->entryById(id);
    const QString name = entry ? entry->name : QStringLiteral("этот конфиг");
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Удаление"));
    box.setIcon(QMessageBox::Question);
    box.setText(QStringLiteral("Удалить «%1»?").arg(name));
    QPushButton *confirmButton = box.addButton(QStringLiteral("Удалить"), QMessageBox::DestructiveRole);
    confirmButton->setObjectName(QStringLiteral("dangerButton"));
    box.addButton(QStringLiteral("Отмена"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() != confirmButton)
        return;
    m_store->removeConfig(id);
    reloadList();
}

void ConfigDialog::selectActive()
{
    const QString id = selectedId();
    if (id.isEmpty())
        return;
    m_store->setActive(id);
    accept();
}
