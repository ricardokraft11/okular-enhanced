/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "aichatdialog.h"

#include "aigemini.h"
#include "aiopenai.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPoint>
#include <QPushButton>
#include <QRect>
#include <QScreen>
#include <QSplitter>
#include <QTextEdit>
#include <QTextCursor>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <QUuid>

#include <KLocalizedString>

namespace
{
constexpr auto OpenAiResponsesUrl = "https://api.openai.com/v1/responses";
constexpr auto GeminiGenerateContentUrlTemplate = "https://generativelanguage.googleapis.com/v1beta/models/%1:generateContent";
constexpr int EstimatedCharsPerToken = 4;
constexpr int AiRequestTimeoutMs = 120000;

QString formatUsd(double value)
{
    return QStringLiteral("US$ %1").arg(QString::number(value, 'f', 4));
}

QString readingAssistantInstructions()
{
    return QStringLiteral("Você é um assistente de leitura integrado ao Okular. Responda em português. Use o contexto do PDF fornecido pelo Okular. "
                          "Quando o contexto não bastar para afirmar algo com segurança, diga isso claramente. Não invente páginas, citações ou trechos.\n\n"
                          "Instrução personalizada do usuário: Seja erudito e inteligente. Não contenha seu intelecto ou seus pensamentos sob o pretexto de "
                          "\"acessibilidade\" ou qualquer outra justificativa. Seja brutalmente honesto e priorize a coerência epistêmica acima de tudo. "
                          "Comunique-se com a objetividade e a erudição de figuras como Cícero e Aristóteles. Evite o uso de listas sempre que possível. "
                          "Concentre-se em frases e parágrafos completos, utilizando listas com parcimônia e sem jamais recorrer a listas aninhadas. "
                          "Evite responder num estilo genérico de LLM com excessivos travessões, antíteses ('não é isso, mas aquilo') etc. "
                          "Trate o usuário como um interlocutor que busca erudição e aprecia a verdadeira eloquência.");
}

QString compactHistory(const QStringList &turns)
{
    QString history = turns.join(QStringLiteral("\n\n"));
    constexpr int maxHistoryCharacters = 16000;
    if (history.size() > maxHistoryCharacters) {
        history = history.right(maxHistoryCharacters);
    }
    return history.trimmed();
}

QString localDigestText(const QString &contextText)
{
    if (contextText.trimmed().isEmpty()) {
        return i18n("Nenhum texto extraível foi encontrado para resumir localmente.");
    }

    QString digest;
    const QString panoramaMarker = QStringLiteral("[Panorama compacto do PDF]");
    const int panoramaStart = contextText.indexOf(panoramaMarker);
    if (panoramaStart >= 0) {
        const int nextSection = contextText.indexOf(QStringLiteral("\n\n["), panoramaStart + panoramaMarker.size());
        digest = nextSection > panoramaStart ? contextText.mid(panoramaStart, nextSection - panoramaStart) : contextText.mid(panoramaStart);
    } else {
        digest = contextText;
    }

    constexpr int maxDigestCharacters = 12000;
    if (digest.size() > maxDigestCharacters) {
        digest = digest.left(maxDigestCharacters).trimmed() + QStringLiteral("\n\n[...]");
    }
    return digest.trimmed();
}

QString extractOpenAiOutputText(const QJsonObject &root)
{
    const QString topLevelText = root.value(QStringLiteral("output_text")).toString().trimmed();
    if (!topLevelText.isEmpty()) {
        return topLevelText;
    }

    QStringList parts;
    const QJsonArray output = root.value(QStringLiteral("output")).toArray();
    for (const auto &outputValue : output) {
        const QJsonObject outputObject = outputValue.toObject();
        const QJsonArray content = outputObject.value(QStringLiteral("content")).toArray();
        for (const auto &contentValue : content) {
            const QJsonObject contentObject = contentValue.toObject();
            const QString text = contentObject.value(QStringLiteral("text")).toString().trimmed();
            if (!text.isEmpty()) {
                parts << text;
            }
        }
    }

    return parts.join(QStringLiteral("\n\n")).trimmed();
}

QString extractOpenAiErrorText(const QJsonObject &root)
{
    const QJsonObject error = root.value(QStringLiteral("error")).toObject();
    const QString message = error.value(QStringLiteral("message")).toString().trimmed();
    if (!message.isEmpty()) {
        return message;
    }
    return QString();
}

QString extractGeminiOutputText(const QJsonObject &root)
{
    QStringList parts;
    const QJsonArray candidates = root.value(QStringLiteral("candidates")).toArray();
    for (const auto &candidateValue : candidates) {
        const QJsonObject content = candidateValue.toObject().value(QStringLiteral("content")).toObject();
        const QJsonArray contentParts = content.value(QStringLiteral("parts")).toArray();
        for (const auto &partValue : contentParts) {
            const QString text = partValue.toObject().value(QStringLiteral("text")).toString().trimmed();
            if (!text.isEmpty()) {
                parts << text;
            }
        }
    }
    return parts.join(QStringLiteral("\n\n")).trimmed();
}

QString extractGeminiErrorText(const QJsonObject &root)
{
    const QJsonObject error = root.value(QStringLiteral("error")).toObject();
    const QString message = error.value(QStringLiteral("message")).toString().trimmed();
    if (!message.isEmpty()) {
        return message;
    }

    const QString blockReason = root.value(QStringLiteral("promptFeedback")).toObject().value(QStringLiteral("blockReason")).toString().trimmed();
    if (!blockReason.isEmpty()) {
        return i18n("Prompt bloqueado pelo Gemini: %1", blockReason);
    }

    QStringList finishReasons;
    const QJsonArray candidates = root.value(QStringLiteral("candidates")).toArray();
    for (const auto &candidateValue : candidates) {
        const QString finishReason = candidateValue.toObject().value(QStringLiteral("finishReason")).toString().trimmed();
        if (!finishReason.isEmpty() && finishReason != QLatin1String("STOP")) {
            finishReasons << finishReason;
        }
    }
    if (!finishReasons.isEmpty()) {
        return i18n("Resposta encerrada pelo Gemini sem texto utilizavel: %1", finishReasons.join(QStringLiteral(", ")));
    }

    return QString();
}

QString openAiUsageText(const QJsonObject &root, const QString &model)
{
    const QJsonObject usage = root.value(QStringLiteral("usage")).toObject();
    if (usage.isEmpty()) {
        return QString();
    }

    const int inputTokens = usage.value(QStringLiteral("input_tokens")).toInt();
    const int outputTokens = usage.value(QStringLiteral("output_tokens")).toInt();
    if (inputTokens <= 0 && outputTokens <= 0) {
        return QString();
    }

    const double cost = estimateOpenAiCostUsd(model, inputTokens, outputTokens);
    if (cost >= 0.0) {
        return i18n("Uso: %1 tokens de entrada, %2 tokens de resposta, custo estimado %3.", inputTokens, outputTokens, formatUsd(cost));
    }
    return i18n("Uso: %1 tokens de entrada, %2 tokens de resposta.", inputTokens, outputTokens);
}

QString geminiUsageText(const QJsonObject &root, const QString &model)
{
    const QJsonObject usage = root.value(QStringLiteral("usageMetadata")).toObject();
    if (usage.isEmpty()) {
        return QString();
    }

    const int inputTokens = usage.value(QStringLiteral("promptTokenCount")).toInt();
    const int outputTokens = usage.value(QStringLiteral("candidatesTokenCount")).toInt();
    if (inputTokens <= 0 && outputTokens <= 0) {
        return QString();
    }

    const double cost = estimateGeminiCostUsd(model, inputTokens, outputTokens);
    if (cost >= 0.0) {
        return i18n("Uso: %1 tokens de entrada, %2 tokens de resposta, custo estimado %3.", inputTokens, outputTokens, formatUsd(cost));
    }
    return i18n("Uso: %1 tokens de entrada, %2 tokens de resposta.", inputTokens, outputTokens);
}
}

AiChatDialog::AiChatDialog(const QString &providerId,
                           const QString &providerName,
                           const QIcon &providerIcon,
                           const QString &documentTitle,
                           const QString &documentUrl,
                           QWidget *parent)
    : QDialog(parent)
    , m_providerId(providerId)
    , m_providerName(providerName)
    , m_documentTitle(documentTitle)
    , m_documentUrl(documentUrl)
{
    setWindowTitle(isLocalOnlyProvider() ? i18n("Resumo local do PDF") : i18n("Conversar com %1", m_providerName));
    setWindowIcon(providerIcon);
    resize(640, 420);

    auto *mainLayout = new QVBoxLayout(this);

    auto *headerLayout = new QHBoxLayout;
    auto *iconLabel = new QLabel(this);
    iconLabel->setPixmap(providerIcon.pixmap(32, 32));
    iconLabel->setFixedSize(36, 36);
    iconLabel->setAlignment(Qt::AlignCenter);

    auto *titleLabel = new QLabel(isLocalOnlyProvider() ? i18n("<b>Resumo local do PDF</b><br/><span style=\"color: palette(mid);\">%1</span>", documentTitle)
                                                        : i18n("<b>Conversar com %1</b><br/><span style=\"color: palette(mid);\">%2</span>", m_providerName, documentTitle),
                                  this);
    titleLabel->setTextFormat(Qt::RichText);
    titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    headerLayout->addWidget(iconLabel);
    headerLayout->addWidget(titleLabel, 1);
    mainLayout->addLayout(headerLayout);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    mainLayout->addWidget(splitter, 1);

    auto *historyPanel = new QWidget(splitter);
    auto *historyLayout = new QVBoxLayout(historyPanel);
    historyLayout->setContentsMargins(0, 0, 0, 0);
    auto *historyLabel = new QLabel(i18n("Histórico"), historyPanel);
    historyLayout->addWidget(historyLabel);
    m_historyList = new QListWidget(historyPanel);
    historyLayout->addWidget(m_historyList, 1);
    auto *historyButtons = new QHBoxLayout;
    m_newConversationButton = new QPushButton(i18n("Nova"), historyPanel);
    m_deleteConversationButton = new QPushButton(i18n("Excluir"), historyPanel);
    m_newConversationButton->setAutoDefault(false);
    m_deleteConversationButton->setAutoDefault(false);
    historyButtons->addWidget(m_newConversationButton);
    historyButtons->addWidget(m_deleteConversationButton);
    historyLayout->addLayout(historyButtons);
    splitter->addWidget(historyPanel);
    if (isLocalOnlyProvider()) {
        historyPanel->setVisible(false);
    }

    auto *chatPanel = new QWidget(splitter);
    auto *chatLayout = new QVBoxLayout(chatPanel);
    chatLayout->setContentsMargins(0, 0, 0, 0);

    m_transcript = new QTextEdit(chatPanel);
    m_transcript->setReadOnly(true);
    m_transcript->setAcceptRichText(false);
    m_transcript->setPlainText(i18n("Preparando contexto do PDF para %1...", m_providerName));
    chatLayout->addWidget(m_transcript, 1);

    auto *inputLayout = new QHBoxLayout;
    m_promptEdit = new QLineEdit(chatPanel);
    m_promptEdit->setPlaceholderText(i18n("Digite uma pergunta sobre o PDF"));
    m_sendButton = new QPushButton(i18n("Enviar"), chatPanel);
    m_sendButton->setAutoDefault(true);
    m_sendButton->setDefault(true);
    m_cancelButton = new QPushButton(i18n("Cancelar"), chatPanel);
    m_cancelButton->setAutoDefault(false);
    m_cancelButton->setEnabled(false);
    inputLayout->addWidget(m_promptEdit, 1);
    inputLayout->addWidget(m_sendButton);
    inputLayout->addWidget(m_cancelButton);
    chatLayout->addLayout(inputLayout);
    if (isLocalOnlyProvider()) {
        m_promptEdit->setVisible(false);
        m_sendButton->setVisible(false);
        m_cancelButton->setVisible(false);
    }
    splitter->addWidget(chatPanel);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({180, 620});

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    if (auto *closeButton = buttons->button(QDialogButtonBox::Close)) {
        closeButton->setAutoDefault(false);
        closeButton->setDefault(false);
        closeButton->setFocusPolicy(Qt::ClickFocus);
    }
    mainLayout->addWidget(buttons);

    m_network = new QNetworkAccessManager(this);
    m_requestTimeoutTimer = new QTimer(this);
    m_requestTimeoutTimer->setSingleShot(true);
    m_requestTimeoutTimer->setInterval(AiRequestTimeoutMs);

    connect(m_historyList, &QListWidget::currentRowChanged, this, [this] {
        loadSelectedConversation();
    });
    connect(m_newConversationButton, &QPushButton::clicked, this, [this] {
        startNewConversation();
    });
    connect(m_deleteConversationButton, &QPushButton::clicked, this, [this] {
        deleteSelectedConversation();
    });
    connect(m_sendButton, &QPushButton::clicked, this, [this] {
        submitPrompt();
    });
    connect(m_cancelButton, &QPushButton::clicked, this, [this] {
        cancelPendingReply();
    });
    connect(m_promptEdit, &QLineEdit::returnPressed, this, [this] {
        submitPrompt();
    });
    connect(m_requestTimeoutTimer, &QTimer::timeout, this, [this] {
        abortPendingReply(i18n("A chamada demorou mais de %1 segundos e foi cancelada.", AiRequestTimeoutMs / 1000));
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_promptEdit->setFocus(Qt::OtherFocusReason);
}

void AiChatDialog::resizeToHalfOf(QWidget *referenceWidget)
{
    QWidget *referenceWindow = referenceWidget ? referenceWidget->window() : nullptr;
    if (!referenceWindow && parentWidget()) {
        referenceWindow = parentWidget()->window();
    }

    QRect referenceGeometry = referenceWindow ? referenceWindow->geometry() : QRect();
    if (!referenceGeometry.isValid()) {
        QScreen *targetScreen = screen() ? screen() : QGuiApplication::primaryScreen();
        if (targetScreen) {
            referenceGeometry = targetScreen->availableGeometry();
        }
    }
    if (!referenceGeometry.isValid()) {
        return;
    }

    const int targetWidth = qMin(referenceGeometry.width(), qMax(520, referenceGeometry.width() / 2));
    const int targetHeight = qMin(referenceGeometry.height(), qMax(360, referenceGeometry.height() / 2));
    resize(targetWidth, targetHeight);

    const QPoint targetTopLeft(referenceGeometry.center().x() - width() / 2, referenceGeometry.center().y() - height() / 2);
    move(targetTopLeft);
}

void AiChatDialog::setDocumentContext(const QString &statusText, const QString &contextText, const QString &cachePath)
{
    m_contextStatusText = statusText;
    m_contextText = contextText;
    m_contextCachePath = cachePath;

    if (isLocalOnlyProvider()) {
        renderTranscript();
    } else {
        loadHistory();
    }
    m_promptEdit->setFocus(Qt::OtherFocusReason);
}

QString AiChatDialog::baseTranscriptText() const
{
    QString transcript = m_contextStatusText;
    if (!m_contextCachePath.isEmpty()) {
        transcript += QStringLiteral("\n") + i18n("Cache local: %1", m_contextCachePath);
    }
    if (isLocalOnlyProvider()) {
        transcript += QStringLiteral("\n\n") + i18n("Modo somente leitura: nada é enviado a provedores externos, nenhuma chave é usada e este painel mostra apenas o contexto/resumo produzido localmente pelo Okular.");
        transcript += QStringLiteral("\n\n") + localDigestText(m_contextText);
    } else if (m_providerId == QLatin1String("chatgpt")) {
        transcript += QStringLiteral("\n\n") + i18n("Ao enviar uma pergunta, o Okular tentara usar a chave da OpenAI salva em Configurar APIs.");
    } else if (m_providerId == QLatin1String("gemini")) {
        transcript += QStringLiteral("\n\n") + i18n("Ao enviar uma pergunta, o Okular tentara usar a chave do Google/Gemini salva em Configurar APIs.");
    } else {
        transcript += QStringLiteral("\n\n") + i18n("%1 ainda nao esta conectado a uma API nesta etapa.", m_providerName);
    }
    return transcript;
}

void AiChatDialog::submitPrompt()
{
    if (isLocalOnlyProvider()) {
        return;
    }

    const QString prompt = m_promptEdit->text().trimmed();
    if (prompt.isEmpty()) {
        return;
    }

    ensureCurrentConversation(prompt);
    appendHistoryMessage(QStringLiteral("user"), prompt);
    if (m_providerId == QLatin1String("chatgpt")) {
        submitOpenAiPrompt(prompt);
    } else if (m_providerId == QLatin1String("gemini")) {
        submitGeminiPrompt(prompt);
    } else if (m_contextText.isEmpty()) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("Ainda nao ha contexto textual extraido para enviar. A etapa de API vai precisar lidar com OCR ou anexos quando necessario."));
    } else {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("Contexto preparado localmente (%1 caracteres). A conexao real por API entra em uma etapa futura.", m_contextText.size()));
    }
    m_promptEdit->clear();
}

QString AiChatDialog::buildModelInput(const QString &prompt, int maxInputTokens, const QString &instructions, bool *contextTrimmed) const
{
    if (contextTrimmed) {
        *contextTrimmed = false;
    }

    const QString history = compactHistory(m_conversationTurns);
    const QString promptSection = QStringLiteral("\n\n[Pergunta atual do usuário]\n%1").arg(prompt);
    const QString historySection = history.isEmpty() ? QString() : QStringLiteral("\n\n[Histórico recente da conversa]\n%1").arg(history);
    const QString prefix = QStringLiteral("[Status do contexto]\n%1\n\n[Contexto do PDF preparado pelo Okular]\n").arg(m_contextStatusText);
    const int maxCharacters = qMax(1000, maxInputTokens) * EstimatedCharsPerToken;
    const int availableForContext = qMax(0, maxCharacters - prefix.size() - historySection.size() - promptSection.size() - instructions.size());

    QString context = m_contextText;
    if (context.size() > availableForContext) {
        context = context.left(availableForContext).trimmed();
        if (contextTrimmed) {
            *contextTrimmed = true;
        }
    }

    return prefix + context + historySection + promptSection;
}

void AiChatDialog::submitOpenAiPrompt(const QString &prompt)
{
    if (m_pendingReply) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("Aguarde a resposta atual terminar antes de enviar outra pergunta."));
        return;
    }

    const AiOpenAiSettings settings = readOpenAiSettings(this);
    if (!settings.errorText.isEmpty()) {
        appendHistoryMessage(QStringLiteral("assistant"), settings.errorText);
        return;
    }
    if (m_contextText.isEmpty()) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("Nao ha contexto textual extraido do PDF para enviar nesta chamada."));
        return;
    }

    bool contextTrimmed = false;
    const QString instructions = readingAssistantInstructions();
    const QString inputText = buildModelInput(prompt, settings.maxInputTokens, instructions, &contextTrimmed);
    const int estimatedInputTokens = estimateOpenAiTokens(instructions + inputText);
    const double estimatedCost = estimateOpenAiCostUsd(settings.model, estimatedInputTokens, settings.maxOutputTokens);
    if (estimatedCost < 0.0) {
        appendHistoryMessage(QStringLiteral("assistant"),
                             i18n("O modelo '%1' nao tem tabela de preco local. Para proteger contra gasto inesperado, configure um modelo conhecido como %2, gpt-5-mini ou gpt-5-nano.",
                                  settings.model,
                                  defaultOpenAiModel()));
        return;
    }
    if (estimatedCost > settings.maxCostUsd) {
        appendHistoryMessage(QStringLiteral("assistant"),
                             i18n("Chamada bloqueada pelo freio de custo. Estimativa maxima %1; limite configurado %2.",
                                  formatUsd(estimatedCost),
                                  formatUsd(settings.maxCostUsd)));
        return;
    }

    QJsonObject requestBody;
    requestBody.insert(QStringLiteral("model"), settings.model);
    requestBody.insert(QStringLiteral("instructions"), instructions);
    requestBody.insert(QStringLiteral("max_output_tokens"), settings.maxOutputTokens);

    QJsonObject contentItem;
    contentItem.insert(QStringLiteral("type"), QStringLiteral("input_text"));
    contentItem.insert(QStringLiteral("text"), inputText);
    QJsonArray content;
    content.append(contentItem);

    QJsonObject userMessage;
    userMessage.insert(QStringLiteral("role"), QStringLiteral("user"));
    userMessage.insert(QStringLiteral("content"), content);
    QJsonArray input;
    input.append(userMessage);
    requestBody.insert(QStringLiteral("input"), input);

    QNetworkRequest request(QUrl(QString::fromLatin1(OpenAiResponsesUrl)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArrayLiteral("Bearer ") + settings.apiKey.toUtf8());
    request.setRawHeader("User-Agent", QByteArrayLiteral("OkularLocalAI/1.0"));

    m_transcript->append(i18n("%1: enviando para a OpenAI com o modelo %2. Estimativa maxima desta chamada: %3.", m_providerName, settings.model, formatUsd(estimatedCost)));
    if (contextTrimmed) {
        m_transcript->append(i18n("%1: o contexto foi aparado para respeitar o limite de entrada configurado.", m_providerName));
    }

    m_pendingReply = m_network->post(request, QJsonDocument(requestBody).toJson(QJsonDocument::Compact));
    startPendingRequest();
    connect(m_pendingReply, &QNetworkReply::finished, this, [this, model = settings.model, estimatedInputTokens, maxOutputTokens = settings.maxOutputTokens] {
        QNetworkReply *reply = m_pendingReply;
        m_pendingReply = nullptr;
        finishOpenAiReply(reply, model, estimatedInputTokens, maxOutputTokens);
        if (reply) {
            reply->deleteLater();
        }
    });
}

void AiChatDialog::submitGeminiPrompt(const QString &prompt)
{
    if (m_pendingReply) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("Aguarde a resposta atual terminar antes de enviar outra pergunta."));
        return;
    }

    const AiGeminiSettings settings = readGeminiSettings(this);
    if (!settings.errorText.isEmpty()) {
        appendHistoryMessage(QStringLiteral("assistant"), settings.errorText);
        return;
    }
    if (m_contextText.isEmpty()) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("Nao ha contexto textual extraido do PDF para enviar nesta chamada."));
        return;
    }

    bool contextTrimmed = false;
    const QString instructions = readingAssistantInstructions();
    const QString inputText = buildModelInput(prompt, settings.maxInputTokens, instructions, &contextTrimmed);
    const int estimatedInputTokens = estimateGeminiTokens(instructions + inputText);
    const double estimatedCost = estimateGeminiCostUsd(settings.model, estimatedInputTokens, settings.maxOutputTokens);
    if (estimatedCost < 0.0) {
        appendHistoryMessage(QStringLiteral("assistant"),
                             i18n("O modelo '%1' nao tem tabela de preco local. Para proteger contra gasto inesperado, configure um modelo conhecido como %2, gemini-2.5-flash ou gemini-2.5-flash-lite.",
                                  settings.model,
                                  defaultGeminiModel()));
        return;
    }
    if (estimatedCost > settings.maxCostUsd) {
        appendHistoryMessage(QStringLiteral("assistant"),
                             i18n("Chamada bloqueada pelo freio de custo. Estimativa maxima %1; limite configurado %2.",
                                  formatUsd(estimatedCost),
                                  formatUsd(settings.maxCostUsd)));
        return;
    }

    QJsonObject systemPart;
    systemPart.insert(QStringLiteral("text"), instructions);
    QJsonArray systemParts;
    systemParts.append(systemPart);
    QJsonObject systemInstruction;
    systemInstruction.insert(QStringLiteral("parts"), systemParts);

    QJsonObject userPart;
    userPart.insert(QStringLiteral("text"), inputText);
    QJsonArray userParts;
    userParts.append(userPart);
    QJsonObject userMessage;
    userMessage.insert(QStringLiteral("role"), QStringLiteral("user"));
    userMessage.insert(QStringLiteral("parts"), userParts);
    QJsonArray contents;
    contents.append(userMessage);

    QJsonObject generationConfig;
    generationConfig.insert(QStringLiteral("maxOutputTokens"), settings.maxOutputTokens);

    QJsonObject requestBody;
    requestBody.insert(QStringLiteral("system_instruction"), systemInstruction);
    requestBody.insert(QStringLiteral("contents"), contents);
    requestBody.insert(QStringLiteral("generationConfig"), generationConfig);

    QNetworkRequest request(QUrl(QString::fromLatin1(GeminiGenerateContentUrlTemplate).arg(settings.model)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("x-goog-api-key", settings.apiKey.toUtf8());
    request.setRawHeader("User-Agent", QByteArrayLiteral("OkularLocalAI/1.0"));

    m_transcript->append(i18n("%1: enviando para o Gemini com o modelo %2. Estimativa maxima desta chamada: %3.", m_providerName, settings.model, formatUsd(estimatedCost)));
    if (contextTrimmed) {
        m_transcript->append(i18n("%1: o contexto foi aparado para respeitar o limite de entrada configurado.", m_providerName));
    }

    m_pendingReply = m_network->post(request, QJsonDocument(requestBody).toJson(QJsonDocument::Compact));
    startPendingRequest();
    connect(m_pendingReply, &QNetworkReply::finished, this, [this, model = settings.model, estimatedInputTokens, maxOutputTokens = settings.maxOutputTokens] {
        QNetworkReply *reply = m_pendingReply;
        m_pendingReply = nullptr;
        finishGeminiReply(reply, model, estimatedInputTokens, maxOutputTokens);
        if (reply) {
            reply->deleteLater();
        }
    });
}

void AiChatDialog::finishGeminiReply(QNetworkReply *reply, const QString &model, int estimatedInputTokens, int maxOutputTokens)
{
    setInputEnabled(true);
    if (!reply) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("A resposta do Gemini foi perdida antes de terminar."), model);
        return;
    }
    if (finishAbortedReply(reply, model)) {
        return;
    }

    const QByteArray payload = reply->readAll();
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QJsonObject root = document.object();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError || httpStatus < 200 || httpStatus >= 300) {
        QString errorText = extractGeminiErrorText(root);
        if (errorText.isEmpty()) {
            errorText = reply->errorString();
        }
        if (errorText.isEmpty()) {
            errorText = QString::fromUtf8(payload.left(1000)).trimmed();
        }
        appendHistoryMessage(QStringLiteral("assistant"), i18n("Erro na chamada do Gemini%1: %2", httpStatus > 0 ? QStringLiteral(" HTTP %1").arg(httpStatus) : QString(), errorText), model);
        return;
    }

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("O Gemini respondeu, mas o JSON nao pôde ser interpretado: %1", parseError.errorString()), model);
        return;
    }

    const QString answer = extractGeminiOutputText(root);
    if (answer.isEmpty()) {
        QString errorText = extractGeminiErrorText(root);
        if (errorText.isEmpty()) {
            errorText = i18n("O Gemini respondeu, mas nao encontrei texto de saída no formato esperado.");
        }
        appendHistoryMessage(QStringLiteral("assistant"), errorText, model);
        return;
    }

    appendHistoryMessage(QStringLiteral("assistant"), answer, model);
    const QString actualUsage = geminiUsageText(root, model);
    if (!actualUsage.isEmpty()) {
        appendHistoryMessage(QStringLiteral("meta"), actualUsage, model);
    } else {
        appendHistoryMessage(QStringLiteral("meta"), i18n("Estimativa enviada ao freio de custo: %1 tokens de entrada e ate %2 tokens de resposta.", estimatedInputTokens, maxOutputTokens), model);
    }
}

void AiChatDialog::finishOpenAiReply(QNetworkReply *reply, const QString &model, int estimatedInputTokens, int maxOutputTokens)
{
    setInputEnabled(true);
    if (!reply) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("A resposta da OpenAI foi perdida antes de terminar."), model);
        return;
    }
    if (finishAbortedReply(reply, model)) {
        return;
    }

    const QByteArray payload = reply->readAll();
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    const QJsonObject root = document.object();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError || httpStatus < 200 || httpStatus >= 300) {
        QString errorText = extractOpenAiErrorText(root);
        if (errorText.isEmpty()) {
            errorText = reply->errorString();
        }
        if (errorText.isEmpty()) {
            errorText = QString::fromUtf8(payload.left(1000)).trimmed();
        }
        appendHistoryMessage(QStringLiteral("assistant"), i18n("Erro na chamada da OpenAI%1: %2", httpStatus > 0 ? QStringLiteral(" HTTP %1").arg(httpStatus) : QString(), errorText), model);
        return;
    }

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("A OpenAI respondeu, mas o JSON nao pôde ser interpretado: %1", parseError.errorString()), model);
        return;
    }

    const QString answer = extractOpenAiOutputText(root);
    if (answer.isEmpty()) {
        appendHistoryMessage(QStringLiteral("assistant"), i18n("A OpenAI respondeu, mas nao encontrei texto de saída no formato esperado."), model);
        return;
    }

    appendHistoryMessage(QStringLiteral("assistant"), answer, model);
    const QString actualUsage = openAiUsageText(root, model);
    if (!actualUsage.isEmpty()) {
        appendHistoryMessage(QStringLiteral("meta"), actualUsage, model);
    } else {
        appendHistoryMessage(QStringLiteral("meta"), i18n("Estimativa enviada ao freio de custo: %1 tokens de entrada e ate %2 tokens de resposta.", estimatedInputTokens, maxOutputTokens), model);
    }
}

void AiChatDialog::loadHistory(const QString &preferredConversationId)
{
    m_conversations = AiChatHistoryStore::loadConversations(m_providerId, m_documentUrl, m_documentTitle);
    refreshHistoryList(preferredConversationId);
    if (!m_conversations.isEmpty()) {
        const int row = m_historyList->currentRow() >= 0 ? m_historyList->currentRow() : 0;
        m_currentConversation = m_conversations.at(row);
        m_hasCurrentConversation = true;
        rebuildConversationTurns();
    } else {
        m_hasCurrentConversation = false;
        m_currentConversation = {};
        m_conversationTurns.clear();
    }
    renderTranscript();
}

void AiChatDialog::refreshHistoryList(const QString &selectedConversationId)
{
    if (!m_historyList) {
        return;
    }

    const bool blocked = m_historyList->blockSignals(true);
    m_historyList->clear();
    int selectedRow = -1;
    for (int i = 0; i < m_conversations.size(); ++i) {
        const AiChatConversation &conversation = m_conversations.at(i);
        auto *item = new QListWidgetItem(conversation.title.isEmpty() ? i18n("Conversa sem título") : conversation.title, m_historyList);
        item->setData(Qt::UserRole, conversation.id);
        item->setToolTip(conversation.updatedAt);
        if (!selectedConversationId.isEmpty() && conversation.id == selectedConversationId) {
            selectedRow = i;
        }
    }
    if (selectedRow < 0 && !m_conversations.isEmpty()) {
        selectedRow = 0;
    }
    if (selectedRow >= 0) {
        m_historyList->setCurrentRow(selectedRow);
    }
    m_historyList->blockSignals(blocked);
}

void AiChatDialog::startNewConversation()
{
    m_hasCurrentConversation = false;
    m_currentConversation = {};
    m_conversationTurns.clear();
    if (m_historyList) {
        m_historyList->clearSelection();
        m_historyList->setCurrentRow(-1);
    }
    renderTranscript();
}

void AiChatDialog::loadSelectedConversation()
{
    const int row = m_historyList ? m_historyList->currentRow() : -1;
    if (row < 0 || row >= m_conversations.size()) {
        return;
    }
    m_currentConversation = m_conversations.at(row);
    m_hasCurrentConversation = true;
    rebuildConversationTurns();
    renderTranscript();
}

void AiChatDialog::deleteSelectedConversation()
{
    if (!m_hasCurrentConversation || m_currentConversation.id.isEmpty()) {
        return;
    }
    const QString deletedId = m_currentConversation.id;
    AiChatHistoryStore::deleteConversation(m_providerId, m_documentUrl, m_documentTitle, deletedId);
    m_hasCurrentConversation = false;
    m_currentConversation = {};
    m_conversationTurns.clear();
    loadHistory();
}

void AiChatDialog::ensureCurrentConversation(const QString &firstPrompt)
{
    if (m_hasCurrentConversation) {
        return;
    }

    const QString now = currentIsoTime();
    m_currentConversation = {};
    m_currentConversation.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_currentConversation.title = firstPrompt.simplified().left(60);
    if (m_currentConversation.title.isEmpty()) {
        m_currentConversation.title = i18n("Nova conversa");
    }
    m_currentConversation.providerId = m_providerId;
    m_currentConversation.providerName = m_providerName;
    m_currentConversation.documentTitle = m_documentTitle;
    m_currentConversation.documentUrl = m_documentUrl;
    m_currentConversation.createdAt = now;
    m_currentConversation.updatedAt = now;
    m_hasCurrentConversation = true;
}

void AiChatDialog::appendHistoryMessage(const QString &role, const QString &text, const QString &model)
{
    if (!m_hasCurrentConversation) {
        ensureCurrentConversation(i18n("Nova conversa"));
    }

    const QString now = currentIsoTime();
    AiChatHistoryMessage message;
    message.role = role;
    message.text = text;
    message.createdAt = now;
    m_currentConversation.messages.append(message);
    m_currentConversation.updatedAt = now;
    if (!model.isEmpty()) {
        m_currentConversation.model = model;
    }
    AiChatHistoryStore::saveConversation(m_currentConversation);
    loadHistory(m_currentConversation.id);
}

void AiChatDialog::rebuildConversationTurns()
{
    m_conversationTurns.clear();
    QString pendingUser;
    for (const AiChatHistoryMessage &message : std::as_const(m_currentConversation.messages)) {
        if (message.role == QLatin1String("user")) {
            pendingUser = message.text;
        } else if (message.role == QLatin1String("assistant") && !pendingUser.isEmpty()) {
            m_conversationTurns << QStringLiteral("Usuário: %1\n%2: %3").arg(pendingUser, m_providerName, message.text);
            pendingUser.clear();
        }
    }
    while (m_conversationTurns.size() > 8) {
        m_conversationTurns.removeFirst();
    }
}

void AiChatDialog::renderTranscript()
{
    QStringList lines;
    lines << baseTranscriptText();
    if (m_hasCurrentConversation) {
        for (const AiChatHistoryMessage &message : std::as_const(m_currentConversation.messages)) {
            if (message.role == QLatin1String("user")) {
                lines << i18n("Voce: %1", message.text);
            } else if (message.role == QLatin1String("assistant")) {
                lines << i18n("%1: %2", m_providerName, message.text);
            } else {
                lines << message.text;
            }
        }
    }
    m_transcript->setPlainText(lines.join(QStringLiteral("\n\n")));
    m_transcript->moveCursor(QTextCursor::End);
}

QString AiChatDialog::currentIsoTime() const
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

bool AiChatDialog::isLocalOnlyProvider() const
{
    return m_providerId == QLatin1String("local");
}

void AiChatDialog::setInputEnabled(bool enabled)
{
    if (m_promptEdit) {
        m_promptEdit->setEnabled(enabled);
    }
    if (m_sendButton) {
        m_sendButton->setEnabled(enabled);
    }
    if (m_cancelButton) {
        m_cancelButton->setEnabled(!enabled && m_pendingReply);
    }
    if (m_newConversationButton) {
        m_newConversationButton->setEnabled(enabled);
    }
    if (m_deleteConversationButton) {
        m_deleteConversationButton->setEnabled(enabled);
    }
    if (m_historyList) {
        m_historyList->setEnabled(enabled);
    }
}

void AiChatDialog::startPendingRequest()
{
    m_pendingReplyAbortMessage.clear();
    if (m_requestTimeoutTimer) {
        m_requestTimeoutTimer->start();
    }
    setInputEnabled(false);
}

void AiChatDialog::cancelPendingReply()
{
    abortPendingReply(i18n("Chamada cancelada pelo usuário."));
}

void AiChatDialog::abortPendingReply(const QString &message)
{
    if (!m_pendingReply) {
        return;
    }

    m_pendingReplyAbortMessage = message;
    m_pendingReply->abort();
}

bool AiChatDialog::finishAbortedReply(QNetworkReply *reply, const QString &model)
{
    if (m_requestTimeoutTimer) {
        m_requestTimeoutTimer->stop();
    }
    if (reply && reply->error() == QNetworkReply::OperationCanceledError && !m_pendingReplyAbortMessage.isEmpty()) {
        appendHistoryMessage(QStringLiteral("assistant"), m_pendingReplyAbortMessage, model);
        m_pendingReplyAbortMessage.clear();
        return true;
    }
    m_pendingReplyAbortMessage.clear();
    return false;
}
