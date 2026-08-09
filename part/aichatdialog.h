/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_AICHATDIALOG_H
#define OKULAR_AICHATDIALOG_H

#include "aichathistory.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QIcon;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;
class QTextEdit;
class QTimer;
class QWidget;

class AiChatDialog : public QDialog
{
public:
    explicit AiChatDialog(const QString &providerId,
                          const QString &providerName,
                          const QIcon &providerIcon,
                          const QString &documentTitle,
                          const QString &documentUrl,
                          QWidget *parent = nullptr);
    void resizeToHalfOf(QWidget *referenceWidget);
    void setDocumentContext(const QString &statusText, const QString &contextText, const QString &cachePath);

private:
    void submitPrompt();
    void submitOpenAiPrompt(const QString &prompt);
    void finishOpenAiReply(QNetworkReply *reply, const QString &model, int estimatedInputTokens, int maxOutputTokens);
    void submitGeminiPrompt(const QString &prompt);
    void finishGeminiReply(QNetworkReply *reply, const QString &model, int estimatedInputTokens, int maxOutputTokens);
    QString buildModelInput(const QString &prompt, int maxInputTokens, const QString &instructions, bool *contextTrimmed) const;
    void setInputEnabled(bool enabled);
    void startPendingRequest();
    void cancelPendingReply();
    void abortPendingReply(const QString &message);
    bool finishAbortedReply(QNetworkReply *reply, const QString &model);
    void loadHistory(const QString &preferredConversationId = QString());
    void refreshHistoryList(const QString &selectedConversationId = QString());
    void startNewConversation();
    void loadSelectedConversation();
    void deleteSelectedConversation();
    void ensureCurrentConversation(const QString &firstPrompt);
    void appendHistoryMessage(const QString &role, const QString &text, const QString &model = QString());
    void rebuildConversationTurns();
    void renderTranscript();
    QString baseTranscriptText() const;
    bool isLocalOnlyProvider() const;
    QString currentIsoTime() const;

    QString m_providerId;
    QString m_providerName;
    QString m_documentTitle;
    QString m_documentUrl;
    QString m_contextText;
    QString m_contextStatusText;
    QString m_contextCachePath;
    QStringList m_conversationTurns;
    QList<AiChatConversation> m_conversations;
    AiChatConversation m_currentConversation;
    bool m_hasCurrentConversation = false;
    QNetworkAccessManager *m_network = nullptr;
    QNetworkReply *m_pendingReply = nullptr;
    QTimer *m_requestTimeoutTimer = nullptr;
    QString m_pendingReplyAbortMessage;
    QTextEdit *m_transcript = nullptr;
    QLineEdit *m_promptEdit = nullptr;
    QPushButton *m_sendButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
    QPushButton *m_newConversationButton = nullptr;
    QPushButton *m_deleteConversationButton = nullptr;
    QListWidget *m_historyList = nullptr;
};

#endif
