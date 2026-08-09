/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_AICHATHISTORY_H
#define OKULAR_AICHATHISTORY_H

#include <QList>
#include <QString>

struct AiChatHistoryMessage {
    QString role;
    QString text;
    QString createdAt;
};

struct AiChatConversation {
    QString id;
    QString title;
    QString providerId;
    QString providerName;
    QString documentTitle;
    QString documentUrl;
    QString model;
    QString createdAt;
    QString updatedAt;
    QList<AiChatHistoryMessage> messages;
};

class AiChatHistoryStore
{
public:
    static QString historyDirectory();
    static QString historyPathFor(const QString &providerId, const QString &documentUrl, const QString &documentTitle);
    static QList<AiChatConversation> loadConversations(const QString &providerId, const QString &documentUrl, const QString &documentTitle);
    static bool saveConversation(const AiChatConversation &conversation);
    static bool deleteConversation(const QString &providerId, const QString &documentUrl, const QString &documentTitle, const QString &conversationId);
};

#endif
