#include "SettingsDialog.h"

#include "CoreClient.h"

#include <QButtonGroup>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(CoreClient *core, const QString &theme, bool systemVpn,
                               const QString &proxyInfo, QWidget *parent)
    : QDialog(parent)
    , m_core(core)
    , m_systemVpn(systemVpn)
{
    setWindowTitle(QStringLiteral("Настройки"));
    resize(560, 590);
    setModal(true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 22);
    root->setSpacing(12);

    auto *title = new QLabel(QStringLiteral("НАСТРОЙКИ"));
    title->setObjectName(QStringLiteral("sectionTitle"));

    auto *themeTitle = new QLabel(QStringLiteral("ТЕМА"));
    themeTitle->setObjectName(QStringLiteral("sectionTitle"));

    auto *themeRow = new QHBoxLayout;
    themeRow->setSpacing(10);
    auto *darkButton = new QPushButton(QStringLiteral("Тёмная"));
    auto *lightButton = new QPushButton(QStringLiteral("Светлая"));
    darkButton->setObjectName(QStringLiteral("themeOption"));
    lightButton->setObjectName(QStringLiteral("themeOption"));
    darkButton->setCheckable(true);
    lightButton->setCheckable(true);
    darkButton->setCursor(Qt::PointingHandCursor);
    lightButton->setCursor(Qt::PointingHandCursor);
    auto *themeGroup = new QButtonGroup(this);
    themeGroup->setExclusive(true);
    themeGroup->addButton(darkButton);
    themeGroup->addButton(lightButton);
    if (theme == QStringLiteral("light"))
        lightButton->setChecked(true);
    else
        darkButton->setChecked(true);
    themeRow->addWidget(darkButton);
    themeRow->addWidget(lightButton);
    themeRow->addStretch();

    auto *modeTitle = new QLabel(QStringLiteral("РЕЖИМ VPN"));
    modeTitle->setObjectName(QStringLiteral("sectionTitle"));

    auto *modeRow = new QHBoxLayout;
    modeRow->setSpacing(10);
    m_systemButton = new QPushButton(QStringLiteral("Системный VPN (TUN)"));
    m_localButton = new QPushButton(QStringLiteral("Только локальный прокси"));
    m_systemButton->setObjectName(QStringLiteral("themeOption"));
    m_localButton->setObjectName(QStringLiteral("themeOption"));
    m_systemButton->setCheckable(true);
    m_localButton->setCheckable(true);
    m_systemButton->setCursor(Qt::PointingHandCursor);
    m_localButton->setCursor(Qt::PointingHandCursor);
    auto *modeGroup = new QButtonGroup(this);
    modeGroup->setExclusive(true);
    modeGroup->addButton(m_systemButton);
    modeGroup->addButton(m_localButton);
    m_systemButton->setChecked(systemVpn);
    m_localButton->setChecked(!systemVpn);
    modeRow->addWidget(m_systemButton);
    modeRow->addWidget(m_localButton);
    modeRow->addStretch();

    auto *modeHint = new QLabel(QStringLiteral(
        "Системный режим направляет весь трафик компьютера через туннель. "
        "При подключении потребуется подтверждение администратора (pkexec)."));
    modeHint->setObjectName(QStringLiteral("dialogHint"));
    modeHint->setWordWrap(true);

    auto *coreTitle = new QLabel(QStringLiteral("ЯДРО"));
    coreTitle->setObjectName(QStringLiteral("sectionTitle"));

    auto *pathLabel = new QLabel(QStringLiteral("Путь к vshvpn-core"));
    pathLabel->setObjectName(QStringLiteral("mutedText"));
    auto *pathRow = new QHBoxLayout;
    pathRow->setSpacing(8);
    m_pathEdit = new QLineEdit;
    m_pathEdit->setText(core->configuredPath());
    m_pathEdit->setPlaceholderText(QStringLiteral("Автоматический поиск"));
    auto *browseButton = new QPushButton(QStringLiteral("Обзор..."));
    pathRow->addWidget(m_pathEdit, 1);
    pathRow->addWidget(browseButton);

    auto *pathHint = new QLabel(QStringLiteral(
        "Пусто — поиск рядом с приложением и в PATH."));
    pathHint->setObjectName(QStringLiteral("dialogHint"));

    m_coreStatus = new QLabel;
    m_coreStatus->setObjectName(QStringLiteral("coreStatus"));
    m_coreStatus->setWordWrap(true);

    auto *proxyTitle = new QLabel(QStringLiteral("ПРОКСИ"));
    proxyTitle->setObjectName(QStringLiteral("sectionTitle"));
    auto *proxyLabel = new QLabel(proxyInfo.isEmpty()
                                      ? QStringLiteral("Подключитесь к серверу, чтобы увидеть локальный прокси.")
                                      : proxyInfo);
    proxyLabel->setObjectName(QStringLiteral("dialogHint"));
    proxyLabel->setWordWrap(true);
    proxyLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto *bypassTitle = new QLabel(QStringLiteral("САЙТЫ БЕЗ VPN"));
    bypassTitle->setObjectName(QStringLiteral("sectionTitle"));
    auto *bypassHint = new QLabel(QStringLiteral(
        "Домены или IP, которые должны открываться напрямую (без VPN). По одному на строку."));
    bypassHint->setObjectName(QStringLiteral("dialogHint"));
    bypassHint->setWordWrap(true);
    m_bypassEdit = new QPlainTextEdit;
    m_bypassEdit->setPlaceholderText(QStringLiteral("youtube.com\nexample.ru\n1.2.3.4"));
    m_bypassEdit->setMinimumHeight(120);
    const QStringList saved = QSettings().value(QStringLiteral("bypassDomains")).toStringList();
    m_bypassEdit->setPlainText(saved.join(QStringLiteral("\n")));

    auto *bottom = new QHBoxLayout;
    auto *doneButton = new QPushButton(QStringLiteral("Готово"));
    doneButton->setObjectName(QStringLiteral("primaryButton"));
    doneButton->setDefault(true);
    bottom->addStretch();
    bottom->addWidget(doneButton);

    root->addWidget(title);
    root->addWidget(themeTitle);
    root->addLayout(themeRow);
    root->addWidget(modeTitle);
    root->addLayout(modeRow);
    root->addWidget(modeHint);
    root->addWidget(coreTitle);
    root->addWidget(pathLabel);
    root->addLayout(pathRow);
    root->addWidget(pathHint);
    root->addWidget(m_coreStatus);
    root->addWidget(proxyTitle);
    root->addWidget(proxyLabel);
    root->addWidget(bypassTitle);
    root->addWidget(bypassHint);
    root->addWidget(m_bypassEdit);
    root->addStretch();
    root->addLayout(bottom);

    connect(darkButton, &QPushButton::clicked, this, [this] {
        emit themeRequested(QStringLiteral("dark"));
    });
    connect(lightButton, &QPushButton::clicked, this, [this] {
        emit themeRequested(QStringLiteral("light"));
    });
    connect(m_systemButton, &QPushButton::clicked, this, [this] {
        m_systemVpn = true;
    });
    connect(m_localButton, &QPushButton::clicked, this, [this] {
        m_systemVpn = false;
    });
    connect(browseButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("Выберите vshvpn-core"), m_pathEdit->text(),
            QStringLiteral("Исполняемые файлы (*)"));
        if (!path.isEmpty())
            m_pathEdit->setText(path);
    });
    connect(m_pathEdit, &QLineEdit::textChanged, this, [this] {
        updateCoreStatus();
    });
    connect(doneButton, &QPushButton::clicked, this, &QDialog::accept);
    if (m_core) {
        connect(m_core, &CoreClient::ready, this, [this] { updateCoreStatus(); });
        connect(m_core, &CoreClient::startFailed, this, [this] { updateCoreStatus(); });
    }
    updateCoreStatus();
}

QString SettingsDialog::corePath() const
{
    return m_pathEdit->text().trimmed();
}

bool SettingsDialog::systemVpn() const
{
    return m_systemVpn;
}

QStringList SettingsDialog::bypassDomains() const
{
    QStringList out;
    const QStringList lines = m_bypassEdit ? m_bypassEdit->toPlainText().split(QChar('\n')) : QStringList();
    for (const QString &line : lines) {
        const QString v = line.trimmed();
        if (!v.isEmpty())
            out << v;
    }
    out.removeDuplicates();
    return out;
}

void SettingsDialog::updateCoreStatus()
{
    if (!m_core || !m_coreStatus)
        return;
    const QString typed = m_pathEdit->text().trimmed();
    const QString resolved = m_core->resolvedPath();
    QString effective;
    if (typed.isEmpty()) {
        effective = resolved;
    } else {
        const QFileInfo info(typed);
        if (info.exists() && info.isFile() && info.isExecutable())
            effective = info.absoluteFilePath();
    }
    QString text;
    if (m_core->isReady() && (typed.isEmpty() || typed == m_core->configuredPath())) {
        text = QStringLiteral("Ядро готово: ") + m_core->coreInfo();
        if (!resolved.isEmpty())
            text += QStringLiteral("\n") + resolved;
    } else if (!typed.isEmpty() && effective.isEmpty()) {
        text = QStringLiteral("Указанный файл не найден или не исполняемый");
    } else if (effective.isEmpty()) {
        text = QStringLiteral("Ядро не найдено — установите vshvpn-core или укажите путь");
    } else {
        text = QStringLiteral("Файл ядра: ") + effective;
    }
    m_coreStatus->setText(text);
}
