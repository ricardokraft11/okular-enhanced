/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "aiconfigdialog.h"

#include "aicontext.h"
#include "config-okular.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#if HAVE_KWALLET
#include <KWallet>
#endif

#include <memory>

namespace
{
constexpr auto ConfigFileName = "okular-ai-apisrc";
constexpr auto WalletFolder = "Okular AI APIs";

QString walletKeyForProvider(const QString &providerId)
{
    return QStringLiteral("%1/api-key").arg(providerId);
}

KSharedConfigPtr aiConfig()
{
    return KSharedConfig::openConfig(QString::fromLatin1(ConfigFileName));
}

#if HAVE_KWALLET
KWallet::Wallet *openWallet(QWidget *parent)
{
    const WId parentWindow = parent ? parent->effectiveWinId() : 0;
    KWallet::Wallet *wallet = KWallet::Wallet::openWallet(KWallet::Wallet::NetworkWallet(), parentWindow);
    if (!wallet) {
        return nullptr;
    }
    const QString walletFolder = QString::fromLatin1(WalletFolder);
    if (!wallet->hasFolder(walletFolder)) {
        wallet->createFolder(walletFolder);
    }
    wallet->setFolder(walletFolder);
    return wallet;
}
#endif
}

AiConfigDialog::AiConfigDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("Configurar APIs"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("configure")));
    resize(640, 520);

    auto *mainLayout = new QVBoxLayout(this);

    auto *costGroup = new QGroupBox(i18n("Freio de custo"), this);
    auto *costLayout = new QFormLayout(costGroup);

    m_contextMode = new QComboBox(costGroup);
    m_contextMode->addItem(i18n("Econômico"), QStringLiteral("economico"));
    m_contextMode->addItem(i18n("Contextual"), QStringLiteral("contextual"));
    m_contextMode->addItem(i18n("Profundo"), QStringLiteral("profundo"));
    costLayout->addRow(i18n("Modo:"), m_contextMode);

    m_maxInputTokens = new QSpinBox(costGroup);
    m_maxInputTokens->setRange(1000, 1000000);
    m_maxInputTokens->setSingleStep(1000);
    m_maxInputTokens->setSuffix(i18n(" tokens"));
    costLayout->addRow(i18n("Entrada máxima:"), m_maxInputTokens);

    m_maxOutputTokens = new QSpinBox(costGroup);
    m_maxOutputTokens->setRange(256, 200000);
    m_maxOutputTokens->setSingleStep(256);
    m_maxOutputTokens->setSuffix(i18n(" tokens"));
    costLayout->addRow(i18n("Resposta máxima:"), m_maxOutputTokens);

    m_maxCostUsd = new QDoubleSpinBox(costGroup);
    m_maxCostUsd->setRange(0.01, 100.0);
    m_maxCostUsd->setDecimals(2);
    m_maxCostUsd->setSingleStep(0.25);
    m_maxCostUsd->setPrefix(QStringLiteral("US$ "));
    costLayout->addRow(i18n("Limite por chamada:"), m_maxCostUsd);

    mainLayout->addWidget(costGroup);

    auto *privacyGroup = new QGroupBox(i18n("Privacidade local"), this);
    auto *privacyLayout = new QVBoxLayout(privacyGroup);
    m_contextCacheEnabled = new QCheckBox(i18n("Salvar cache textual local dos PDFs"), privacyGroup);
    privacyLayout->addWidget(m_contextCacheEnabled);

    auto *cacheNote = new QLabel(i18n("Quando ativado, o Okular guarda o contexto textual preparado para acelerar novas conversas com o mesmo PDF. Deixe desativado para documentos confidenciais."), privacyGroup);
    cacheNote->setWordWrap(true);
    privacyLayout->addWidget(cacheNote);

    m_autoPurgeLocalAiData = new QCheckBox(i18n("Purgar cache e histórico locais automaticamente"), privacyGroup);
    privacyLayout->addWidget(m_autoPurgeLocalAiData);

    auto *retentionLayout = new QFormLayout;
    m_localAiDataMaxAgeDays = new QSpinBox(privacyGroup);
    m_localAiDataMaxAgeDays->setRange(1, 3650);
    m_localAiDataMaxAgeDays->setSuffix(i18n(" dias"));
    retentionLayout->addRow(i18n("Idade máxima:"), m_localAiDataMaxAgeDays);

    m_localAiDataMaxSizeMiB = new QSpinBox(privacyGroup);
    m_localAiDataMaxSizeMiB->setRange(1, 10240);
    m_localAiDataMaxSizeMiB->setSuffix(i18n(" MiB"));
    retentionLayout->addRow(i18n("Tamanho máximo:"), m_localAiDataMaxSizeMiB);
    privacyLayout->addLayout(retentionLayout);

    m_clearContextCacheButton = new QPushButton(i18n("Limpar cache textual agora"), privacyGroup);
    m_clearContextCacheButton->setAutoDefault(false);
    privacyLayout->addWidget(m_clearContextCacheButton, 0, Qt::AlignLeft);
    mainLayout->addWidget(privacyGroup);

    auto *tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("aiApiProviderTabs"));
    mainLayout->addWidget(tabs, 1);

    auto addProviderPage = [this, tabs](const QString &providerId, const QString &providerName, const QString &modelPlaceholder) {
        auto *page = new QWidget(tabs);
        auto *layout = new QFormLayout(page);

        ProviderWidgets widgets;
        widgets.enabled = new QCheckBox(i18n("Ativar"), page);
        layout->addRow(QString(), widgets.enabled);

        widgets.model = new QLineEdit(page);
        widgets.model->setPlaceholderText(modelPlaceholder);
        layout->addRow(i18n("Modelo:"), widgets.model);

        widgets.apiKey = new QLineEdit(page);
        widgets.apiKey->setEchoMode(QLineEdit::Password);
        widgets.apiKey->setPlaceholderText(i18n("Cole uma nova chave para salvar no KWallet"));
        layout->addRow(i18n("Chave de API:"), widgets.apiKey);

        widgets.removeKey = new QCheckBox(i18n("Apagar chave salva"), page);
        layout->addRow(QString(), widgets.removeKey);

        auto *note = new QLabel(i18n("As chaves nao sao salvas em arquivo de texto; esta etapa usa KWallet quando disponivel."), page);
        note->setWordWrap(true);
        layout->addRow(QString(), note);

        m_providerWidgets.insert(providerId, widgets);
        tabs->addTab(page, providerName);
    };

    addProviderPage(QStringLiteral("chatgpt"), QStringLiteral("ChatGPT"), i18n("ex.: gpt-5.1"));
    addProviderPage(QStringLiteral("claude"), QStringLiteral("Claude"), i18n("ex.: modelo da Anthropic"));
    addProviderPage(QStringLiteral("gemini"), QStringLiteral("Gemini"), i18n("ex.: modelo do Gemini"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    mainLayout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &AiConfigDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_clearContextCacheButton, &QPushButton::clicked, this, [this] {
        QString errorText;
        if (clearAiContextCache(&errorText)) {
            QMessageBox::information(this, i18n("Cache limpo"), i18n("O cache textual local dos PDFs foi apagado."));
        } else {
            QMessageBox::warning(this, i18n("Erro ao limpar cache"), errorText);
        }
    });
    connect(m_autoPurgeLocalAiData, &QCheckBox::toggled, this, [this](bool enabled) {
        m_localAiDataMaxAgeDays->setEnabled(enabled);
        m_localAiDataMaxSizeMiB->setEnabled(enabled);
    });

    loadSettings();
}

void AiConfigDialog::accept()
{
    if (saveSettings()) {
        QDialog::accept();
    }
}

void AiConfigDialog::loadSettings()
{
    const auto config = aiConfig();
    const KConfigGroup general = config->group(QStringLiteral("General"));
    setComboToData(m_contextMode, general.readEntry(QStringLiteral("ContextMode"), QStringLiteral("economico")));
    m_maxInputTokens->setValue(general.readEntry(QStringLiteral("MaxInputTokens"), 60000));
    m_maxOutputTokens->setValue(general.readEntry(QStringLiteral("MaxOutputTokens"), 4096));
    m_maxCostUsd->setValue(general.readEntry(QStringLiteral("MaxCostUsd"), 1.00));
    m_contextCacheEnabled->setChecked(general.readEntry(QStringLiteral("CacheContextText"), false));
    m_autoPurgeLocalAiData->setChecked(general.readEntry(QStringLiteral("AutoPurgeLocalAiData"), true));
    m_localAiDataMaxAgeDays->setValue(general.readEntry(QStringLiteral("LocalAiDataMaxAgeDays"), 30));
    m_localAiDataMaxSizeMiB->setValue(general.readEntry(QStringLiteral("LocalAiDataMaxSizeMiB"), 100));
    m_localAiDataMaxAgeDays->setEnabled(m_autoPurgeLocalAiData->isChecked());
    m_localAiDataMaxSizeMiB->setEnabled(m_autoPurgeLocalAiData->isChecked());

    for (auto it = m_providerWidgets.begin(); it != m_providerWidgets.end(); ++it) {
        const QString providerId = it.key();
        ProviderWidgets &widgets = it.value();
        const KConfigGroup provider = config->group(QStringLiteral("Provider %1").arg(providerId));
        widgets.enabled->setChecked(provider.readEntry(QStringLiteral("Enabled"), false));
        widgets.model->setText(provider.readEntry(QStringLiteral("Model"), QString()));
        const bool hasKey = provider.readEntry(QStringLiteral("HasApiKey"), false);
        if (hasKey) {
            widgets.apiKey->setPlaceholderText(i18n("Chave salva no KWallet; deixe em branco para manter"));
        }
    }
}

bool AiConfigDialog::saveSettings()
{
    const auto config = aiConfig();
    KConfigGroup general = config->group(QStringLiteral("General"));
    general.writeEntry(QStringLiteral("ContextMode"), m_contextMode->currentData().toString());
    general.writeEntry(QStringLiteral("MaxInputTokens"), m_maxInputTokens->value());
    general.writeEntry(QStringLiteral("MaxOutputTokens"), m_maxOutputTokens->value());
    general.writeEntry(QStringLiteral("MaxCostUsd"), m_maxCostUsd->value());
    general.writeEntry(QStringLiteral("CacheContextText"), m_contextCacheEnabled->isChecked());
    general.writeEntry(QStringLiteral("AutoPurgeLocalAiData"), m_autoPurgeLocalAiData->isChecked());
    general.writeEntry(QStringLiteral("LocalAiDataMaxAgeDays"), m_localAiDataMaxAgeDays->value());
    general.writeEntry(QStringLiteral("LocalAiDataMaxSizeMiB"), m_localAiDataMaxSizeMiB->value());

    bool needsWallet = false;
    for (auto it = m_providerWidgets.constBegin(); it != m_providerWidgets.constEnd(); ++it) {
        const ProviderWidgets &widgets = it.value();
        if (!widgets.apiKey->text().isEmpty() || widgets.removeKey->isChecked()) {
            needsWallet = true;
            break;
        }
    }

#if HAVE_KWALLET
    std::unique_ptr<KWallet::Wallet> wallet;
    if (needsWallet) {
        wallet.reset(openWallet(this));
        if (!wallet) {
            QMessageBox::warning(this, i18n("KWallet indisponível"), i18n("Nao foi possivel abrir o KWallet. As chaves de API nao foram salvas."));
            return false;
        }
    }
#else
    if (needsWallet) {
        QMessageBox::warning(this, i18n("KWallet indisponível"), i18n("Esta build do Okular nao tem suporte a KWallet. As chaves de API nao foram salvas."));
        return false;
    }
#endif

    for (auto it = m_providerWidgets.begin(); it != m_providerWidgets.end(); ++it) {
        const QString providerId = it.key();
        ProviderWidgets &widgets = it.value();
        KConfigGroup provider = config->group(QStringLiteral("Provider %1").arg(providerId));
        provider.writeEntry(QStringLiteral("Enabled"), widgets.enabled->isChecked());
        provider.writeEntry(QStringLiteral("Model"), widgets.model->text().trimmed());

        bool hasKey = provider.readEntry(QStringLiteral("HasApiKey"), false);
#if HAVE_KWALLET
        if (wallet) {
            const QString walletKey = walletKeyForProvider(providerId);
            if (widgets.removeKey->isChecked()) {
                wallet->removeEntry(walletKey);
                hasKey = false;
            }
            const QString newApiKey = widgets.apiKey->text();
            if (!newApiKey.isEmpty()) {
                if (wallet->writePassword(walletKey, newApiKey) != 0) {
                    QMessageBox::warning(this, i18n("Erro ao salvar chave"), i18n("Nao foi possivel salvar a chave de API de %1 no KWallet.", providerId));
                    return false;
                }
                hasKey = true;
            }
        }
#endif
        provider.writeEntry(QStringLiteral("HasApiKey"), hasKey);
    }

    config->sync();
    return true;
}

void AiConfigDialog::setComboToData(QComboBox *combo, const QString &value)
{
    const int index = combo->findData(value);
    combo->setCurrentIndex(index >= 0 ? index : 0);
}
