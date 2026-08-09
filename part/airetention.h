/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_AIRETENTION_H
#define OKULAR_AIRETENTION_H

#include <QString>

struct AiRetentionSettings {
    bool enabled = true;
    int maxAgeDays = 30;
    int maxSizeMiB = 100;
};

AiRetentionSettings readAiRetentionSettings();
bool purgeAiDataDirectory(const QString &directory, const AiRetentionSettings &settings, QString *errorText = nullptr);

#endif
