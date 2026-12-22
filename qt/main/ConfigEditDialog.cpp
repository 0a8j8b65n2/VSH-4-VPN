#include "ConfigEditDialog.h"

#include "ConfigStore.h"
#include "CountryData.h"
#include "VlessLink.h"

#include <QComboBox>
#include <QCompleter>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

ConfigEditDialog::ConfigEditDialog(const QJsonObject &initialRaw, const QString &name,
                                   const QString &country, bool editMode,
                                   const QString &bridgeId,
                                   const QList<ConfigEntry> *allEntries,
                                   const QString &selfId, QWidget *parent)
    : QDialog(parent)
{
    CountryData::init();
    setWindowTitle(editMode ? QStringLiteral("Изменить конфигурацию")
                            : QStringLiteral("Новый конфиг"));
    resize(580, 700);
    setModal(true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 22);
    root->setSpacing(12);

    auto *title = new QLabel(QStringLiteral("КОНФИГУРАЦИЯ"));
    title->setObjectName(QStringLiteral("sectionTitle"));

    auto *nameLabel = new QLabel(QStringLiteral("Название"));
    nameLabel->setObjectName(QStringLiteral("mutedText"));
    m_nameEdit = new QLineEdit;
    m_nameEdit->setPlaceholderText(QStringLiteral("Будет взято из remarks"));
    m_nameEdit->setText(name);

    auto *countryLabel = new QLabel(QStringLiteral("Страна и флаг"));
    countryLabel->setObjectName(QStringLiteral("mutedText"));
    m_countryCombo = new QComboBox;
    m_countryCombo->setIconSize(QSize(24, 18));
    m_countryCombo->addItem(CountryData::flagIcon(QString()), QStringLiteral("Определить автоматически"), QString());
    const auto &countries = CountryData::countries();
    for (const CountryInfo &info : countries) {
        m_countryCombo->addItem(CountryData::flagIcon(info.code),
                                info.name + QStringLiteral(" (") + info.code + QStringLiteral(")"),
                                info.code);
    }
    m_countryCombo->setEditable(true);
    m_countryCombo->setInsertPolicy(QComboBox::NoInsert);
    m_countryCombo->setMaxVisibleItems(14);
    if (QCompleter *completer = m_countryCombo->completer()) {
        completer->setCompletionMode(QCompleter::PopupCompletion);
        completer->setFilterMode(Qt::MatchContains);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
    }

    QString detectedName = name;
    QString detectedCountry = country.toUpper();
    if (detectedName.isEmpty() && !initialRaw.isEmpty()) {
        ConfigEntry temp;
        temp.raw = initialRaw;
        ConfigStore::enrich(temp);
        detectedName = ConfigStore::deriveName(temp);
    }
    if (detectedName == QStringLiteral("Конфиг"))
        detectedName.clear();
    if (detectedCountry.isEmpty() && !initialRaw.isEmpty())
        detectedCountry = CountryData::detectCountry(initialRaw.value(QStringLiteral("remarks")).toString());
    if (!detectedName.isEmpty() && m_nameEdit->text().isEmpty())
        m_nameEdit->setText(detectedName);
    if (!detectedCountry.isEmpty()) {
        const int idx = m_countryCombo->findData(detectedCountry);
        if (idx >= 0)
            m_countryCombo->setCurrentIndex(idx);
    }

    auto *bridgeLabel = new QLabel(QStringLiteral("Мост"));
    bridgeLabel->setObjectName(QStringLiteral("mutedText"));
    m_bridgeCombo = new QComboBox;
    m_bridgeCombo->addItem(QStringLiteral("Автоматически (если сервер недоступен напрямую)"), QString());
    m_bridgeCombo->addItem(QStringLiteral("Напрямую"), QStringLiteral("direct"));
    if (allEntries) {
        for (const ConfigEntry &entry : *allEntries) {
            if (entry.id == selfId)
                continue;
            QString label = entry.name;
            if (!entry.server.isEmpty())
                label += QStringLiteral(" · ") + entry.server;
            m_bridgeCombo->addItem(label, entry.id);
        }
    }
    const int bridgeIndex = m_bridgeCombo->findData(bridgeId);
    m_bridgeCombo->setCurrentIndex(bridgeIndex >= 0 ? bridgeIndex : 0);

    auto *bridgeHint = new QLabel(QStringLiteral(
        "Локальный Go-мост направляет трафик к этому серверу через выбранный рабочий конфиг."));
    bridgeHint->setObjectName(QStringLiteral("dialogHint"));
    bridgeHint->setWordWrap(true);

    auto *jsonLabel = new QLabel(QStringLiteral("JSON конфигурации или ссылка vless://"));
    jsonLabel->setObjectName(QStringLiteral("mutedText"));
    m_jsonEdit = new QPlainTextEdit;
    m_jsonEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_jsonEdit->setPlaceholderText(QStringLiteral("Вставьте JSON-конфиг Xray или ссылку vless://..."));
    if (!initialRaw.isEmpty())
        m_jsonEdit->setPlainText(QString::fromUtf8(QJsonDocument(initialRaw).toJson(QJsonDocument::Indented)));

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    auto *cancelButton = new QPushButton(QStringLiteral("Отмена"));
    auto *saveButton = new QPushButton(QStringLiteral("Сохранить"));
    saveButton->setObjectName(QStringLiteral("primaryButton"));
    saveButton->setDefault(true);
    buttons->addStretch();
    buttons->addWidget(cancelButton);
    buttons->addWidget(saveButton);

    root->addWidget(title);
    root->addWidget(nameLabel);
    root->addWidget(m_nameEdit);
    root->addWidget(countryLabel);
    root->addWidget(m_countryCombo);
    root->addWidget(bridgeLabel);
    root->addWidget(m_bridgeCombo);
    root->addWidget(bridgeHint);
    root->addWidget(jsonLabel);
    root->addWidget(m_jsonEdit, 1);
    root->addLayout(buttons);

    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(saveButton, &QPushButton::clicked, this, &ConfigEditDialog::accept);
}

QString ConfigEditDialog::configName() const
{
    return m_nameEdit->text().trimmed();
}

QString ConfigEditDialog::countryCode() const
{
    const QString text = m_countryCombo->currentText().trimmed();
    if (text.isEmpty())
        return {};
    const int current = m_countryCombo->currentIndex();
    if (current >= 0 && m_countryCombo->itemText(current) == text)
        return m_countryCombo->itemData(current).toString().toUpper();
    for (int i = 0; i < m_countryCombo->count(); ++i) {
        if (m_countryCombo->itemText(i).compare(text, Qt::CaseInsensitive) == 0)
            return m_countryCombo->itemData(i).toString().toUpper();
    }
    for (int i = 1; i < m_countryCombo->count(); ++i) {
        if (m_countryCombo->itemText(i).contains(text, Qt::CaseInsensitive))
            return m_countryCombo->itemData(i).toString().toUpper();
    }
    return {};
}

QString ConfigEditDialog::bridgeId() const
{
    return m_bridgeCombo ? m_bridgeCombo->currentData().toString() : QString();
}

QJsonObject ConfigEditDialog::rawConfig() const
{
    return m_result;
}

void ConfigEditDialog::accept()
{
    const QString text = m_jsonEdit->toPlainText().trimmed();
    QJsonObject obj;
    QString error;
    if (text.contains(QStringLiteral("vless://"), Qt::CaseInsensitive)) {
        const QStringList links = VlessLink::extractLinks(text);
        if (links.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Ошибка"),
                                 QStringLiteral("Не удалось распознать ссылку vless://"));
            return;
        }
        if (links.size() > 1) {
            QMessageBox::warning(this, QStringLiteral("Ошибка"),
                                 QStringLiteral("В этой форме можно сохранить один конфиг. "
                                                "Для нескольких ключей используйте «Вставить JSON / vless» в списке конфигураций."));
            return;
        }
        if (!VlessLink::parse(links.first(), &obj, &error)) {
            QMessageBox::warning(this, QStringLiteral("Ошибка"), error);
            return;
        }
        if (m_nameEdit->text().trimmed().isEmpty()) {
            ConfigEntry temp;
            temp.raw = obj;
            ConfigStore::enrich(temp);
            m_nameEdit->setText(ConfigStore::deriveName(temp));
        }
        if (m_countryCombo->currentIndex() <= 0) {
            const QString detected = CountryData::detectCountry(
                obj.value(QStringLiteral("remarks")).toString());
            if (!detected.isEmpty()) {
                const int idx = m_countryCombo->findData(detected);
                if (idx >= 0)
                    m_countryCombo->setCurrentIndex(idx);
            }
        }
        m_jsonEdit->setPlainText(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented)));
    } else {
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            QMessageBox::warning(this, QStringLiteral("Ошибка"),
                                 QStringLiteral("Некорректный JSON: ") + parseError.errorString());
            return;
        }
        if (!doc.isObject()) {
            QMessageBox::warning(this, QStringLiteral("Ошибка"),
                                 QStringLiteral("Конфиг должен быть JSON-объектом или ссылкой vless://"));
            return;
        }
        obj = doc.object();
    }
    if (!ConfigStore::validateConfig(obj, &error)) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"), error);
        return;
    }
    m_result = obj;
    QDialog::accept();
}
