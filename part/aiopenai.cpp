/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "aiopenai.h"

#include "config-okular.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#if HAVE_KWALLET
#include <KWallet>
#endif

#include <QWidget>

#include <memory>

namespace
{
constexpr auto ConfigFileName = "okular-ai-apisrc";
constexpr auto WalletFolder = "Okular AI APIs";
constexpr int EstimatedCharsPerToken = 4;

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
        return nullptr;
    }
    if (!wallet->setFolder(walletFolder)) {
        return nullptr;
    }
    return wallet;
}
#endif

QString normalizedModel(QString model)
{
    model = model.trimmed();
    const int snapshotSeparator = model.indexOf(QLatin1String("-20"));
    if (snapshotSeparator > 0) {
        return model.left(snapshotSeparator);
    }
    return model;
}

QString apiModelFromConfiguredModel(const QString &configuredModel)
{
    const QString trimmed = configuredModel.trimmed();
    if (trimmed.isEmpty()) {
        return defaultOpenAiModel();
    }

    const QString lower = trimmed.toLower();
    if (lower.contains(QLatin1String("chatgpt"))) {
        if (lower.contains(QLatin1String("5.5"))) {
            return QStringLiteral("gpt-5.5");
        }
        if (lower.contains(QLatin1String("5.2"))) {
            return QStringLiteral("gpt-5.2");
        }
        if (lower.contains(QLatin1String("5.1"))) {
            return QStringLiteral("gpt-5.1");
        }
        if (lower.contains(QLatin1String("5"))) {
            return defaultOpenAiModel();
        }
        if (lower.contains(QLatin1String("4o"))) {
            return QStringLiteral("gpt-4o");
        }
    }

    return trimmed;
}
}

QString defaultOpenAiModel()
{
    return QStringLiteral("gpt-5.1");
}

int estimateOpenAiTokens(const QString &text)
{
    return (text.size() + EstimatedCharsPerToken - 1) / EstimatedCharsPerToken;
}

AiOpenAiPrice openAiPriceForModel(const QString &model)
{
    const QString normalized = normalizedModel(model);

    if (normalized == QLatin1String("gpt-5.5") || normalized == QLatin1String("gpt-5.5-chat-latest")) {
        return {true, 5.0, 30.0};
    }
    if (normalized == QLatin1String("gpt-5.4") || normalized == QLatin1String("gpt-5.4-chat-latest")) {
        return {true, 2.50, 15.0};
    }
    if (normalized == QLatin1String("gpt-5.4-mini")) {
        return {true, 0.75, 4.50};
    }
    if (normalized == QLatin1String("gpt-5.2") || normalized == QLatin1String("gpt-5.2-chat-latest")) {
        return {true, 1.75, 14.0};
    }
    if (normalized == QLatin1String("gpt-5.1") || normalized == QLatin1String("gpt-5.1-chat-latest") || normalized == QLatin1String("gpt-5")
        || normalized == QLatin1String("gpt-5-chat-latest")) {
        return {true, 1.25, 10.0};
    }
    if (normalized == QLatin1String("gpt-5-mini") || normalized == QLatin1String("gpt-5.1-mini")) {
        return {true, 0.25, 2.0};
    }
    if (normalized == QLatin1String("gpt-5-nano") || normalized == QLatin1String("gpt-5.1-nano")) {
        return {true, 0.05, 0.40};
    }
    if (normalized == QLatin1String("gpt-4.1")) {
        return {true, 2.0, 8.0};
    }
    if (normalized == QLatin1String("gpt-4.1-mini") || normalized == QLatin1String("gpt-4o-mini")) {
        return {true, 0.15, 0.60};
    }
    if (normalized == QLatin1String("gpt-4.1-nano")) {
        return {true, 0.10, 0.40};
    }
    if (normalized == QLatin1String("gpt-4o")) {
        return {true, 2.50, 10.0};
    }

    return {};
}

double estimateOpenAiCostUsd(const QString &model, int inputTokens, int outputTokens)
{
    const AiOpenAiPrice price = openAiPriceForModel(model);
    if (!price.known) {
        return -1.0;
    }

    return (static_cast<double>(inputTokens) * price.inputUsdPerMillionTokens + static_cast<double>(outputTokens) * price.outputUsdPerMillionTokens) / 1000000.0;
}

AiOpenAiSettings readOpenAiSettings(QWidget *parent)
{
    AiOpenAiSettings settings;

    const auto config = aiConfig();
    const KConfigGroup general = config->group(QStringLiteral("General"));
    settings.maxInputTokens = general.readEntry(QStringLiteral("MaxInputTokens"), settings.maxInputTokens);
    settings.maxOutputTokens = general.readEntry(QStringLiteral("MaxOutputTokens"), settings.maxOutputTokens);
    settings.maxCostUsd = general.readEntry(QStringLiteral("MaxCostUsd"), settings.maxCostUsd);

    const KConfigGroup provider = config->group(QStringLiteral("Provider chatgpt"));
    settings.enabled = provider.readEntry(QStringLiteral("Enabled"), false);
    settings.hasApiKey = provider.readEntry(QStringLiteral("HasApiKey"), false);
    settings.model = apiModelFromConfiguredModel(provider.readEntry(QStringLiteral("Model"), QString()));

    if (!settings.enabled) {
        settings.errorText = i18n("ChatGPT esta desativado em Configurar APIs.");
        return settings;
    }
    if (!settings.hasApiKey) {
        settings.errorText = i18n("Nenhuma chave da OpenAI foi salva para ChatGPT em Configurar APIs.");
        return settings;
    }

#if HAVE_KWALLET
    std::unique_ptr<KWallet::Wallet> wallet(openWallet(parent));
    if (!wallet) {
        settings.errorText = i18n("Nao foi possivel abrir o KWallet para ler a chave da OpenAI.");
        return settings;
    }

    QString password;
    if (wallet->readPassword(walletKeyForProvider(QStringLiteral("chatgpt")), password) != 0 || password.trimmed().isEmpty()) {
        settings.errorText = i18n("A chave da OpenAI nao foi encontrada no KWallet. Salve a chave novamente em Configurar APIs.");
        return settings;
    }

    settings.apiKey = password.trimmed();
#else
    settings.errorText = i18n("Esta build do Okular nao tem suporte a KWallet para ler a chave da OpenAI.");
#endif

    return settings;
}
