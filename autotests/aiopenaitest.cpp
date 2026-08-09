/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../part/aiopenai.h"

#include <QTest>

class AiOpenAiTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void priceForGpt54MiniUsesCurrentOutputRate();
    void snapshotModelKeepsBasePricing();
    void unknownModelKeepsCostGuardClosed();
};

void AiOpenAiTest::priceForGpt54MiniUsesCurrentOutputRate()
{
    const AiOpenAiPrice price = openAiPriceForModel(QStringLiteral("gpt-5.4-mini"));

    QVERIFY(price.known);
    QCOMPARE(price.inputUsdPerMillionTokens, 0.75);
    QCOMPARE(price.outputUsdPerMillionTokens, 4.50);
    QCOMPARE(estimateOpenAiCostUsd(QStringLiteral("gpt-5.4-mini"), 1000000, 1000000), 5.25);
}

void AiOpenAiTest::snapshotModelKeepsBasePricing()
{
    const AiOpenAiPrice price = openAiPriceForModel(QStringLiteral("gpt-5.4-mini-2026-05-01"));

    QVERIFY(price.known);
    QCOMPARE(price.outputUsdPerMillionTokens, 4.50);
}

void AiOpenAiTest::unknownModelKeepsCostGuardClosed()
{
    QVERIFY(!openAiPriceForModel(QStringLiteral("experimental-model")).known);
    QCOMPARE(estimateOpenAiCostUsd(QStringLiteral("experimental-model"), 1000, 1000), -1.0);
}

QTEST_GUILESS_MAIN(AiOpenAiTest)

#include "aiopenaitest.moc"
