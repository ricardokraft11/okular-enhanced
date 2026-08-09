/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "aigemini.h"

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
constexpr int GeminiLongContextThreshold = 200000;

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
    model = model.trimmed().toLower();
    if (model.startsWith(QLatin1String("models/"))) {
        model = model.mid(7);
    }
    return model;
}

QString apiModelFromConfiguredModel(const QString &configuredModel)
{
    const QString trimmed = configuredModel.trimmed();
    if (trimmed.isEmpty()) {
        return defaultGeminiModel();
    }

    const QString lower = trimmed.toLower();
    if (lower == QLatin1String("gemini 3.1 pro") || lower == QLatin1String("gemini-3.1-pro")) {
        return QStringLiteral("gemini-3.1-pro-preview");
    }
    if (lower == QLatin1String("gemini 3.1 flash lite") || lower == QLatin1String("gemini-3.1-flash-lite")) {
        return QStringLiteral("gemini-3.1-flash-lite-preview");
    }
    if (lower == QLatin1String("gemini 3 flash") || lower == QLatin1String("gemini-3-flash")) {
        return QStringLiteral("gemini-3-flash-preview");
    }
    if (lower == QLatin1String("gemini 2.5 pro")) {
        return QStringLiteral("gemini-2.5-pro");
    }
    if (lower == QLatin1String("gemini 2.5 flash")) {
        return QStringLiteral("gemini-2.5-flash");
    }
    if (lower == QLatin1String("gemini 2.5 flash lite") || lower == QLatin1String("gemini 2.5 flash-lite")) {
        return QStringLiteral("gemini-2.5-flash-lite");
    }

    return trimmed;
}
}

QString defaultGeminiModel()
{
    return QStringLiteral("gemini-3.1-flash-lite-preview");
}

int estimateGeminiTokens(const QString &text)
{
    return (text.size() + EstimatedCharsPerToken - 1) / EstimatedCharsPerToken;
}

AiGeminiPrice geminiPriceForModel(const QString &model, int inputTokens)
{
    const QString normalized = normalizedModel(model);

    if (normalized == QLatin1String("gemini-3.1-pro-preview") || normalized == QLatin1String("gemini-3.1-pro-preview-customtools")) {
        if (inputTokens > GeminiLongContextThreshold) {
            return {true, 4.0, 18.0};
        }
        return {true, 2.0, 12.0};
    }
    if (normalized == QLatin1String("gemini-3.1-flash-lite-preview")) {
        return {true, 0.25, 1.50};
    }
    if (normalized == QLatin1String("gemini-3-flash-preview")) {
        return {true, 0.50, 3.0};
    }
    if (normalized == QLatin1String("gemini-2.5-pro")) {
        if (inputTokens > GeminiLongContextThreshold) {
            return {true, 2.50, 15.0};
        }
        return {true, 1.25, 10.0};
    }
    if (normalized == QLatin1String("gemini-2.5-flash")) {
        return {true, 0.30, 2.50};
    }
    if (normalized == QLatin1String("gemini-2.5-flash-lite")) {
        return {true, 0.10, 0.40};
    }

    return {};
}

double estimateGeminiCostUsd(const QString &model, int inputTokens, int outputTokens)
{
    const AiGeminiPrice price = geminiPriceForModel(model, inputTokens);
    if (!price.known) {
        return -1.0;
    }

    return (static_cast<double>(inputTokens) * price.inputUsdPerMillionTokens + static_cast<double>(outputTokens) * price.outputUsdPerMillionTokens) / 1000000.0;
}

AiGeminiSettings readGeminiSettings(QWidget *parent)
{
    AiGeminiSettings settings;

    const auto config = aiConfig();
    const KConfigGroup general = config->group(QStringLiteral("General"));
    settings.maxInputTokens = general.readEntry(QStringLiteral("MaxInputTokens"), settings.maxInputTokens);
    settings.maxOutputTokens = general.readEntry(QStringLiteral("MaxOutputTokens"), settings.maxOutputTokens);
    settings.maxCostUsd = general.readEntry(QStringLiteral("MaxCostUsd"), settings.maxCostUsd);

    const KConfigGroup provider = config->group(QStringLiteral("Provider gemini"));
    settings.enabled = provider.readEntry(QStringLiteral("Enabled"), false);
    settings.hasApiKey = provider.readEntry(QStringLiteral("HasApiKey"), false);
    settings.model = apiModelFromConfiguredModel(provider.readEntry(QStringLiteral("Model"), QString()));

    if (!settings.enabled) {
        settings.errorText = i18n("Gemini esta desativado em Configurar APIs.");
        return settings;
    }
    if (!settings.hasApiKey) {
        settings.errorText = i18n("Nenhuma chave do Google/Gemini foi salva em Configurar APIs.");
        return settings;
    }

#if HAVE_KWALLET
    std::unique_ptr<KWallet::Wallet> wallet(openWallet(parent));
    if (!wallet) {
        settings.errorText = i18n("Nao foi possivel abrir o KWallet para ler a chave do Gemini.");
        return settings;
    }

    QString password;
    if (wallet->readPassword(walletKeyForProvider(QStringLiteral("gemini")), password) != 0 || password.trimmed().isEmpty()) {
        settings.errorText = i18n("A chave do Gemini nao foi encontrada no KWallet. Salve a chave novamente em Configurar APIs.");
        return settings;
    }

    settings.apiKey = password.trimmed();
#else
    settings.errorText = i18n("Esta build do Okular nao tem suporte a KWallet para ler a chave do Gemini.");
#endif

    return settings;
}
