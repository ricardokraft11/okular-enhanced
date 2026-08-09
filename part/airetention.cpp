/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "airetention.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QList>

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <algorithm>
#include <utility>

namespace
{
constexpr auto ConfigFileName = "okular-ai-apisrc";

struct RetainedFile {
    QString path;
    QDateTime modifiedAt;
    qint64 size = 0;
};

QList<RetainedFile> retainedFiles(const QString &directory)
{
    QList<RetainedFile> files;
    QDirIterator it(directory, QDir::Files | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        files.append({info.absoluteFilePath(), info.lastModified().toUTC(), info.size()});
    }
    return files;
}
}

AiRetentionSettings readAiRetentionSettings()
{
    AiRetentionSettings settings;
    const auto config = KSharedConfig::openConfig(QString::fromLatin1(ConfigFileName));
    const KConfigGroup general = config->group(QStringLiteral("General"));
    settings.enabled = general.readEntry(QStringLiteral("AutoPurgeLocalAiData"), settings.enabled);
    settings.maxAgeDays = qBound(1, general.readEntry(QStringLiteral("LocalAiDataMaxAgeDays"), settings.maxAgeDays), 3650);
    settings.maxSizeMiB = qBound(1, general.readEntry(QStringLiteral("LocalAiDataMaxSizeMiB"), settings.maxSizeMiB), 10240);
    return settings;
}

bool purgeAiDataDirectory(const QString &directory, const AiRetentionSettings &settings, QString *errorText)
{
    if (errorText) {
        errorText->clear();
    }
    if (!settings.enabled || directory.isEmpty()) {
        return true;
    }

    const QDir dir(directory);
    if (!dir.exists()) {
        return true;
    }

    QList<RetainedFile> files = retainedFiles(directory);
    const QDateTime cutoff = QDateTime::currentDateTimeUtc().addDays(-settings.maxAgeDays);
    for (int index = files.size() - 1; index >= 0; --index) {
        const RetainedFile file = files.at(index);
        if (file.modifiedAt.isValid() && file.modifiedAt < cutoff) {
            if (!QFile::remove(file.path)) {
                if (errorText) {
                    *errorText = i18n("Não foi possível apagar o dado local antigo de IA em %1.", file.path);
                }
                return false;
            }
            files.removeAt(index);
        }
    }

    qint64 totalSize = 0;
    for (const RetainedFile &file : std::as_const(files)) {
        totalSize += file.size;
    }

    const qint64 maxTotalSize = static_cast<qint64>(settings.maxSizeMiB) * 1024 * 1024;
    if (totalSize <= maxTotalSize) {
        return true;
    }

    std::sort(files.begin(), files.end(), [](const RetainedFile &left, const RetainedFile &right) {
        return left.modifiedAt < right.modifiedAt;
    });

    for (const RetainedFile &file : std::as_const(files)) {
        if (totalSize <= maxTotalSize) {
            break;
        }
        if (!QFile::remove(file.path)) {
            if (errorText) {
                *errorText = i18n("Não foi possível reduzir os dados locais de IA removendo %1.", file.path);
            }
            return false;
        }
        totalSize -= file.size;
    }

    return true;
}
