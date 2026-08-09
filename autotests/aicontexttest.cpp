/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../part/aicontext.h"
#include "../part/airetention.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class AiContextTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void cacheDirectoryIsPrivateToUser();
    void clearContextCacheRemovesStoredText();
    void purgeDataDirectoryHonorsAgeAndSizeLimits();
};

void AiContextTest::cacheDirectoryIsPrivateToUser()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    qputenv("XDG_CACHE_HOME", QFile::encodeName(tempDir.path()));
    QStandardPaths::setTestModeEnabled(false);

    const QString cacheDir = aiContextCacheDirectory();
    QVERIFY2(cacheDir.startsWith(tempDir.path()), qPrintable(cacheDir));
    QVERIFY(QFileInfo(cacheDir).isDir());

    const QFileDevice::Permissions permissions = QFile::permissions(cacheDir);
    QVERIFY(permissions & QFileDevice::ReadOwner);
    QVERIFY(permissions & QFileDevice::WriteOwner);
    QVERIFY(permissions & QFileDevice::ExeOwner);
    QVERIFY(!(permissions & QFileDevice::ReadGroup));
    QVERIFY(!(permissions & QFileDevice::WriteGroup));
    QVERIFY(!(permissions & QFileDevice::ExeGroup));
    QVERIFY(!(permissions & QFileDevice::ReadOther));
    QVERIFY(!(permissions & QFileDevice::WriteOther));
    QVERIFY(!(permissions & QFileDevice::ExeOther));
}

void AiContextTest::clearContextCacheRemovesStoredText()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    qputenv("XDG_CACHE_HOME", QFile::encodeName(tempDir.path()));
    QStandardPaths::setTestModeEnabled(false);

    const QString cacheDir = aiContextCacheDirectory();
    QVERIFY(QDir(cacheDir).exists());

    QFile staleFile(QDir(cacheDir).filePath(QStringLiteral("stale-context.json")));
    QVERIFY(staleFile.open(QIODevice::WriteOnly));
    staleFile.write("sensitive pdf text");
    staleFile.close();
    QVERIFY(QFileInfo::exists(staleFile.fileName()));

    QString errorText;
    QVERIFY2(clearAiContextCache(&errorText), qPrintable(errorText));
    QVERIFY(errorText.isEmpty());
    QVERIFY(!QFileInfo::exists(staleFile.fileName()));
}

void AiContextTest::purgeDataDirectoryHonorsAgeAndSizeLimits()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString dir = tempDir.path();
    auto setModifiedAt = [](const QString &path, const QDateTime &time) {
        QFile file(path);
        if (!file.open(QIODevice::ReadWrite)) {
            return false;
        }
        const bool ok = file.setFileTime(time, QFileDevice::FileModificationTime);
        file.close();
        return ok;
    };

    QFile staleFile(QDir(dir).filePath(QStringLiteral("stale.json")));
    QVERIFY(staleFile.open(QIODevice::WriteOnly));
    staleFile.write("old sensitive text");
    staleFile.close();
    QVERIFY(setModifiedAt(staleFile.fileName(), QDateTime::currentDateTimeUtc().addDays(-45)));

    QFile olderLargeFile(QDir(dir).filePath(QStringLiteral("older-large.json")));
    QVERIFY(olderLargeFile.open(QIODevice::WriteOnly));
    olderLargeFile.write(QByteArray(800 * 1024, 'a'));
    olderLargeFile.close();
    QVERIFY(setModifiedAt(olderLargeFile.fileName(), QDateTime::currentDateTimeUtc().addDays(-3)));

    QFile newerLargeFile(QDir(dir).filePath(QStringLiteral("newer-large.json")));
    QVERIFY(newerLargeFile.open(QIODevice::WriteOnly));
    newerLargeFile.write(QByteArray(800 * 1024, 'b'));
    newerLargeFile.close();
    QVERIFY(setModifiedAt(newerLargeFile.fileName(), QDateTime::currentDateTimeUtc().addDays(-1)));

    AiRetentionSettings settings;
    settings.enabled = true;
    settings.maxAgeDays = 30;
    settings.maxSizeMiB = 1;

    QString errorText;
    QVERIFY2(purgeAiDataDirectory(dir, settings, &errorText), qPrintable(errorText));
    QVERIFY(errorText.isEmpty());
    QVERIFY(!QFileInfo::exists(staleFile.fileName()));
    QVERIFY(!QFileInfo::exists(olderLargeFile.fileName()));
    QVERIFY(QFileInfo::exists(newerLargeFile.fileName()));
}

QTEST_GUILESS_MAIN(AiContextTest)

#include "aicontexttest.moc"
