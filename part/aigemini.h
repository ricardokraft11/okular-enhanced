/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_AIGEMINI_H
#define OKULAR_AIGEMINI_H

#include <QString>

class QWidget;

struct AiGeminiSettings {
    bool enabled = false;
    bool hasApiKey = false;
    QString apiKey;
    QString model;
    int maxInputTokens = 60000;
    int maxOutputTokens = 4096;
    double maxCostUsd = 1.0;
    QString errorText;
};

struct AiGeminiPrice {
    bool known = false;
    double inputUsdPerMillionTokens = 0.0;
    double outputUsdPerMillionTokens = 0.0;
};

AiGeminiSettings readGeminiSettings(QWidget *parent);
AiGeminiPrice geminiPriceForModel(const QString &model, int inputTokens);
double estimateGeminiCostUsd(const QString &model, int inputTokens, int outputTokens);
int estimateGeminiTokens(const QString &text);
QString defaultGeminiModel();

#endif
