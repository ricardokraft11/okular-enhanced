/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "aichathistory.h"

#include "airetention.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

namespace
{
QString documentKey(const QString &providerId, const QString &documentUrl, const QString &documentTitle)
{
    const QString seed = providerId + QLatin1Char('|') + (documentUrl.isEmpty() ? documentTitle : documentUrl);
    return QString::fromLatin1(QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QJsonObject messageToJson(const AiChatHistoryMessage &message)
{
    QJsonObject object;
    object.insert(QStringLiteral("role"), message.role);
    object.insert(QStringLiteral("text"), message.text);
    object.insert(QStringLiteral("createdAt"), message.createdAt);
    return object;
}

AiChatHistoryMessage messageFromJson(const QJsonObject &object)
{
    AiChatHistoryMessage message;
    message.role = object.value(QStringLiteral("role")).toString();
    message.text = object.value(QStringLiteral("text")).toString();
    message.createdAt = object.value(QStringLiteral("createdAt")).toString();
    return message;
}

QJsonObject conversationToJson(const AiChatConversation &conversation)
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), conversation.id);
    object.insert(QStringLiteral("title"), conversation.title);
    object.insert(QStringLiteral("providerId"), conversation.providerId);
    object.insert(QStringLiteral("providerName"), conversation.providerName);
    object.insert(QStringLiteral("documentTitle"), conversation.documentTitle);
    object.insert(QStringLiteral("documentUrl"), conversation.documentUrl);
    object.insert(QStringLiteral("model"), conversation.model);
    object.insert(QStringLiteral("createdAt"), conversation.createdAt);
    object.insert(QStringLiteral("updatedAt"), conversation.updatedAt);

    QJsonArray messages;
    for (const AiChatHistoryMessage &message : conversation.messages) {
        messages.append(messageToJson(message));
    }
    object.insert(QStringLiteral("messages"), messages);
    return object;
}

AiChatConversation conversationFromJson(const QJsonObject &object)
{
    AiChatConversation conversation;
    conversation.id = object.value(QStringLiteral("id")).toString();
    conversation.title = object.value(QStringLiteral("title")).toString();
    conversation.providerId = object.value(QStringLiteral("providerId")).toString();
    conversation.providerName = object.value(QStringLiteral("providerName")).toString();
    conversation.documentTitle = object.value(QStringLiteral("documentTitle")).toString();
    conversation.documentUrl = object.value(QStringLiteral("documentUrl")).toString();
    conversation.model = object.value(QStringLiteral("model")).toString();
    conversation.createdAt = object.value(QStringLiteral("createdAt")).toString();
    conversation.updatedAt = object.value(QStringLiteral("updatedAt")).toString();

    const QJsonArray messages = object.value(QStringLiteral("messages")).toArray();
    for (const auto &value : messages) {
        const AiChatHistoryMessage message = messageFromJson(value.toObject());
        if (!message.role.isEmpty() && !message.text.isEmpty()) {
            conversation.messages.append(message);
        }
    }
    return conversation;
}

bool writeConversations(const QString &path, const QList<AiChatConversation> &conversations)
{
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);

    QJsonArray items;
    for (const AiChatConversation &conversation : conversations) {
        items.append(conversationToJson(conversation));
    }
    root.insert(QStringLiteral("conversations"), items);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        return false;
    }
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}
}

QString AiChatHistoryStore::historyDirectory()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString dir = (base.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/share") : base) + QStringLiteral("/okular-ai-chat");
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return dir;
}

QString AiChatHistoryStore::historyPathFor(const QString &providerId, const QString &documentUrl, const QString &documentTitle)
{
    return historyDirectory() + QLatin1Char('/') + documentKey(providerId, documentUrl, documentTitle) + QStringLiteral(".json");
}

QList<AiChatConversation> AiChatHistoryStore::loadConversations(const QString &providerId, const QString &documentUrl, const QString &documentTitle)
{
    purgeAiDataDirectory(historyDirectory(), readAiRetentionSettings());

    QList<AiChatConversation> conversations;
    QFile file(historyPathFor(providerId, documentUrl, documentTitle));
    if (!file.open(QIODevice::ReadOnly)) {
        return conversations;
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    const QJsonArray items = document.object().value(QStringLiteral("conversations")).toArray();
    for (const auto &value : items) {
        AiChatConversation conversation = conversationFromJson(value.toObject());
        if (!conversation.id.isEmpty()) {
            conversations.append(conversation);
        }
    }

    std::sort(conversations.begin(), conversations.end(), [](const AiChatConversation &left, const AiChatConversation &right) {
        return left.updatedAt > right.updatedAt;
    });
    return conversations;
}

bool AiChatHistoryStore::saveConversation(const AiChatConversation &conversation)
{
    purgeAiDataDirectory(historyDirectory(), readAiRetentionSettings());

    QList<AiChatConversation> conversations = loadConversations(conversation.providerId, conversation.documentUrl, conversation.documentTitle);
    bool replaced = false;
    for (AiChatConversation &existing : conversations) {
        if (existing.id == conversation.id) {
            existing = conversation;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        conversations.prepend(conversation);
    }

    std::sort(conversations.begin(), conversations.end(), [](const AiChatConversation &left, const AiChatConversation &right) {
        return left.updatedAt > right.updatedAt;
    });
    return writeConversations(historyPathFor(conversation.providerId, conversation.documentUrl, conversation.documentTitle), conversations);
}

bool AiChatHistoryStore::deleteConversation(const QString &providerId, const QString &documentUrl, const QString &documentTitle, const QString &conversationId)
{
    QList<AiChatConversation> conversations = loadConversations(providerId, documentUrl, documentTitle);
    const qsizetype oldSize = conversations.size();
    conversations.erase(std::remove_if(conversations.begin(),
                                       conversations.end(),
                                       [&conversationId](const AiChatConversation &conversation) {
                                           return conversation.id == conversationId;
                                       }),
                        conversations.end());
    if (conversations.size() == oldSize) {
        return true;
    }
    return writeConversations(historyPathFor(providerId, documentUrl, documentTitle), conversations);
}
