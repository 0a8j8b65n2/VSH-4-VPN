#include "ConfigEditDialog.h"

#include "ConfigStore.h"
#include "CountryData.h"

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
                                   const QString &country, bool editMode, QWidget *parent)
    : QDialog(parent)
{
    CountryData::init();
    setWindowTitle(editMode ? QStringLiteral("Изменить конфигурацию")
                            : QStringLiteral("Новый конфиг"));
    resize(560, 600);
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

    auto *jsonLabel = new QLabel(QStringLiteral("JSON конфигурации"));
    jsonLabel->setObjectName(QStringLiteral("mutedText"));
    m_jsonEdit = new QPlainTextEdit;
    m_jsonEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_jsonEdit->setPlaceholderText(QStringLiteral("Вставьте JSON-конфиг Xray"));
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

QJsonObject ConfigEditDialog::rawConfig() const
{
    return m_result;
}

void ConfigEditDialog::accept()
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(m_jsonEdit->toPlainText().toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"),
                             QStringLiteral("Некорректный JSON: ") + parseError.errorString());
        return;
    }
    if (!doc.isObject()) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"),
                             QStringLiteral("Конфиг должен быть JSON-объектом"));
        return;
    }
    const QJsonObject obj = doc.object();
    QString error;
    if (!ConfigStore::validateConfig(obj, &error)) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"), error);
        return;
    }
    m_result = obj;
    QDialog::accept();
}
