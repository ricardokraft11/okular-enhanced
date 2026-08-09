/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "aicontext.h"

#include "airetention.h"
#include "core/document.h"
#include "core/page.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

namespace
{
constexpr int EstimatedCharsPerToken = 4;
constexpr int CacheFormatVersion = 3;
constexpr int MaxContextualPageExtractions = 80;
constexpr const char *ContextAlgorithmVersion = "hybrid-context-v3";

struct AiContextSettings {
    QString mode = QStringLiteral("economico");
    int maxInputTokens = 60000;
    int maxOutputTokens = 4096;
    double maxCostUsd = 1.0;
    bool cacheContextText = false;
};

struct PageText {
    int pageNumber = 0;
    QString text;
};

AiContextSettings readSettings()
{
    AiContextSettings settings;
    const auto config = KSharedConfig::openConfig(QStringLiteral("okular-ai-apisrc"));
    const KConfigGroup general = config->group(QStringLiteral("General"));
    settings.mode = general.readEntry(QStringLiteral("ContextMode"), settings.mode);
    if (settings.mode != QLatin1String("economico") && settings.mode != QLatin1String("contextual") && settings.mode != QLatin1String("profundo")) {
        settings.mode = QStringLiteral("economico");
    }
    settings.maxInputTokens = general.readEntry(QStringLiteral("MaxInputTokens"), settings.maxInputTokens);
    settings.maxOutputTokens = general.readEntry(QStringLiteral("MaxOutputTokens"), settings.maxOutputTokens);
    settings.maxCostUsd = general.readEntry(QStringLiteral("MaxCostUsd"), settings.maxCostUsd);
    settings.cacheContextText = general.readEntry(QStringLiteral("CacheContextText"), settings.cacheContextText);
    return settings;
}

int contextCharacterBudget(const AiContextSettings &settings)
{
    const int configuredBudget = qMax(1000, settings.maxInputTokens) * EstimatedCharsPerToken;
    if (settings.mode == QLatin1String("economico")) {
        return qMin(configuredBudget, 16000);
    }
    if (settings.mode == QLatin1String("contextual")) {
        return qMin(configuredBudget, 120000);
    }
    return configuredBudget;
}

QString modeLabel(const QString &mode)
{
    if (mode == QLatin1String("economico")) {
        return i18n("Econômico");
    }
    if (mode == QLatin1String("profundo")) {
        return i18n("Profundo");
    }
    return i18n("Contextual");
}

QString cleanPageText(QString text)
{
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    while (text.contains(QStringLiteral("\n\n\n"))) {
        text.replace(QStringLiteral("\n\n\n"), QStringLiteral("\n\n"));
    }
    return text.trimmed();
}

QString compactPageText(const QString &text, int maxCharacters)
{
    const QString simplified = text.simplified();
    if (maxCharacters <= 0 || simplified.size() <= maxCharacters) {
        return simplified.left(qMax(0, maxCharacters));
    }

    const QString omission = QStringLiteral(" [...] ");
    if (maxCharacters <= omission.size() + 24) {
        return simplified.left(maxCharacters).trimmed();
    }

    int headCharacters = qMin(qMax(48, maxCharacters * 2 / 3), maxCharacters - omission.size() - 24);
    int tailCharacters = maxCharacters - headCharacters - omission.size();
    if (tailCharacters <= 0) {
        return simplified.left(maxCharacters).trimmed();
    }

    return simplified.left(headCharacters).trimmed() + omission + simplified.right(tailCharacters).trimmed();
}

bool appendChunkWithinBudget(QStringList *chunks, int *usedCharacters, int budget, QString chunk, bool *truncated)
{
    chunk = chunk.trimmed();
    if (chunk.isEmpty()) {
        return true;
    }

    const int separatorCharacters = chunks->isEmpty() ? 0 : 2;
    const int availableCharacters = budget - *usedCharacters - separatorCharacters;
    if (availableCharacters <= 0) {
        *truncated = true;
        return false;
    }

    if (chunk.size() > availableCharacters) {
        chunk = chunk.left(availableCharacters).trimmed();
        *truncated = true;
    }
    if (chunk.isEmpty()) {
        return false;
    }

    chunks->append(chunk);
    *usedCharacters += chunk.size() + separatorCharacters;
    return true;
}

QList<int> orderedPages(int pageCount, int currentPage, const QString &mode)
{
    QList<int> pages;
    QSet<int> seen;
    auto add = [&](int page) {
        if (page >= 0 && page < pageCount && !seen.contains(page)) {
            pages.append(page);
            seen.insert(page);
        }
    };

    if (mode == QLatin1String("economico")) {
        add(currentPage);
        add(currentPage - 1);
        add(currentPage + 1);
        add(0);
        add(1);
        add(pageCount - 1);
        return pages;
    }

    if (mode == QLatin1String("contextual")) {
        for (int page = currentPage - 2; page <= currentPage + 2; ++page) {
            add(page);
        }
        for (int page = 0; page < qMin(pageCount, 10); ++page) {
            add(page);
        }
    }

    for (int page = 0; page < pageCount; ++page) {
        add(page);
    }
    return pages;
}

QList<int> contextualFullPriorityPages(int pageCount, int currentPage)
{
    QList<int> pages;
    QSet<int> seen;
    auto add = [&](int page) {
        if (page >= 0 && page < pageCount && !seen.contains(page)) {
            pages.append(page);
            seen.insert(page);
        }
    };

    for (int page = currentPage - 2; page <= currentPage + 2; ++page) {
        add(page);
    }
    for (int page = 0; page < qMin(pageCount, 5); ++page) {
        add(page);
    }
    add(pageCount - 1);
    return pages;
}

QList<int> contextualScanPages(int pageCount, int currentPage)
{
    QList<int> pages;
    QSet<int> seen;
    auto add = [&](int page) {
        if (pages.size() >= qMin(pageCount, MaxContextualPageExtractions)) {
            return;
        }
        if (page >= 0 && page < pageCount && !seen.contains(page)) {
            pages.append(page);
            seen.insert(page);
        }
    };

    for (int page = currentPage - 2; page <= currentPage + 2; ++page) {
        add(page);
    }
    for (int page = 0; page < qMin(pageCount, 20); ++page) {
        add(page);
    }
    add(pageCount - 1);
    for (int page = 0; page < pageCount; ++page) {
        add(page);
    }
    return pages;
}

QString documentFingerprint(Okular::Document *document, const AiContextSettings &settings, int currentPage)
{
    const QUrl url = document->currentDocument();
    QString seed = url.toString(QUrl::FullyEncoded);
    if (url.isLocalFile()) {
        const QFileInfo info(url.toLocalFile());
        seed += QStringLiteral("|%1|%2").arg(info.size()).arg(info.lastModified().toUTC().toString(Qt::ISODate));
    }
    seed += QStringLiteral("|algorithm=%1|pages=%2|mode=%3|maxInput=%4|maxOutput=%5|maxUsd=%6|current=%7")
                .arg(QString::fromLatin1(ContextAlgorithmVersion))
                .arg(document->pages())
                .arg(settings.mode)
                .arg(settings.maxInputTokens)
                .arg(settings.maxOutputTokens)
                .arg(settings.maxCostUsd)
                .arg(currentPage);

    return QString::fromLatin1(QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString cachePathFor(Okular::Document *document, const AiContextSettings &settings, int currentPage)
{
    return aiContextCacheDirectory() + QLatin1Char('/') + documentFingerprint(document, settings, currentPage) + QStringLiteral(".json");
}

bool loadContextFromCache(const QString &cachePath, AiDocumentContext *context)
{
    if (cachePath.isEmpty()) {
        return false;
    }

    QFile file(cachePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        return false;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("version")).toInt() != CacheFormatVersion) {
        return false;
    }

    context->contextMode = root.value(QStringLiteral("contextMode")).toString();
    context->contextText = root.value(QStringLiteral("contextText")).toString();
    context->pageCount = root.value(QStringLiteral("pageCount")).toInt();
    context->extractedPages = root.value(QStringLiteral("extractedPages")).toInt();
    context->totalCharacters = root.value(QStringLiteral("totalCharacters")).toInt();
    context->contextCharacters = root.value(QStringLiteral("contextCharacters")).toInt();
    context->estimatedInputTokens = root.value(QStringLiteral("estimatedInputTokens")).toInt();
    context->summarizedPages = root.value(QStringLiteral("summarizedPages")).toInt();
    context->fullTextPages = root.value(QStringLiteral("fullTextPages")).toInt();
    context->truncated = root.value(QStringLiteral("truncated")).toBool();
    context->hasText = root.value(QStringLiteral("hasText")).toBool();
    context->hybridContext = root.value(QStringLiteral("hybridContext")).toBool();
    context->pageScanLimited = root.value(QStringLiteral("pageScanLimited")).toBool();
    context->loadedFromCache = true;
    return true;
}

void saveContextToCache(const QString &cachePath, const AiDocumentContext &context)
{
    if (cachePath.isEmpty()) {
        return;
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), CacheFormatVersion);
    root.insert(QStringLiteral("algorithm"), QString::fromLatin1(ContextAlgorithmVersion));
    root.insert(QStringLiteral("createdAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    root.insert(QStringLiteral("contextMode"), context.contextMode);
    root.insert(QStringLiteral("contextText"), context.contextText);
    root.insert(QStringLiteral("pageCount"), context.pageCount);
    root.insert(QStringLiteral("extractedPages"), context.extractedPages);
    root.insert(QStringLiteral("totalCharacters"), context.totalCharacters);
    root.insert(QStringLiteral("contextCharacters"), context.contextCharacters);
    root.insert(QStringLiteral("estimatedInputTokens"), context.estimatedInputTokens);
    root.insert(QStringLiteral("summarizedPages"), context.summarizedPages);
    root.insert(QStringLiteral("fullTextPages"), context.fullTextPages);
    root.insert(QStringLiteral("truncated"), context.truncated);
    root.insert(QStringLiteral("hasText"), context.hasText);
    root.insert(QStringLiteral("hybridContext"), context.hybridContext);
    root.insert(QStringLiteral("pageScanLimited"), context.pageScanLimited);

    QDir().mkpath(QFileInfo(cachePath).absolutePath());
    QFile::setPermissions(QFileInfo(cachePath).absolutePath(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    QSaveFile file(cachePath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        if (file.commit()) {
            QFile::setPermissions(cachePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        }
    }
}

QString contextStatusText(const AiDocumentContext &context)
{
    if (!context.hasText) {
        return i18n("Contexto do PDF: nenhum texto extraível foi encontrado. PDFs escaneados ainda vão precisar de OCR em uma etapa futura.");
    }

    QString status;
    if (context.hybridContext) {
        status = i18n("Contexto do PDF pronto: modo Contextual híbrido, texto detectado em %1/%2 páginas, panorama compacto de %3 páginas e %4 páginas em texto integral, cerca de %5 tokens de entrada.",
                      context.extractedPages,
                      context.pageCount,
                      context.summarizedPages,
                      context.fullTextPages,
                      context.estimatedInputTokens);
    } else {
        status = i18n("Contexto do PDF pronto: modo %1, texto detectado em %2/%3 páginas, cerca de %4 tokens de entrada.",
                      modeLabel(context.contextMode),
                      context.extractedPages,
                      context.pageCount,
                      context.estimatedInputTokens);
    }
    if (context.truncated) {
        status += QLatin1Char(' ') + i18n("Nem todo o texto integral coube no freio de custo.");
    }
    if (context.pageScanLimited) {
        status += QLatin1Char(' ') + i18n("Para evitar travar a interface, este modo analisou uma seleção prioritária de páginas; use o modo Profundo para varrer todas.");
    }
    if (context.loadedFromCache) {
        status += QLatin1Char(' ') + i18n("Carregado do cache local.");
    }
    return status;
}

QList<PageText> collectTextPages(Okular::Document *document, const QList<int> &pageNumbers, AiDocumentContext *context)
{
    QList<PageText> pages;
    for (int pageNumber : pageNumbers) {
        const Okular::Page *page = document->page(pageNumber);
        if (!page) {
            continue;
        }
        if (!page->hasTextPage()) {
            document->requestTextPage(pageNumber);
        }

        const QString pageText = cleanPageText(page->text(nullptr));
        if (pageText.isEmpty()) {
            continue;
        }

        pages.append({pageNumber, pageText});
        ++context->extractedPages;
        context->totalCharacters += pageText.size();
        context->hasText = true;
    }
    return pages;
}

QString textForPage(const QList<PageText> &pages, int pageNumber)
{
    for (const PageText &page : pages) {
        if (page.pageNumber == pageNumber) {
            return page.text;
        }
    }
    return QString();
}

void buildHybridContext(const QList<PageText> &pages, int currentPage, int budget, AiDocumentContext *context)
{
    context->hybridContext = true;
    context->summarizedPages = pages.size();

    QStringList chunks;
    int usedCharacters = 0;

    const int digestBudget = qBound(2500, budget * 35 / 100, 45000);
    const int perPageDigestCharacters = qBound(48, (digestBudget - 1000) / qMax(1, pages.size()) - 18, 900);
    QStringList digestLines;
    digestLines << i18n("[Panorama compacto do PDF]");
    digestLines << i18n("As linhas abaixo são um resumo heurístico local, página por página, para dar ao modelo uma visão global do documento sem enviar todo o texto integral.");
    for (const PageText &page : pages) {
        digestLines << i18n("- Página %1: %2", page.pageNumber + 1, compactPageText(page.text, perPageDigestCharacters));
    }
    appendChunkWithinBudget(&chunks, &usedCharacters, budget, digestLines.join(QLatin1Char('\n')), &context->truncated);

    appendChunkWithinBudget(&chunks,
                            &usedCharacters,
                            budget,
                            i18n("[Trechos integrais prioritários]\nAs páginas abaixo entram completas porque estão próximas da leitura atual ou ajudam a identificar o início/fim do documento."),
                            &context->truncated);

    QSet<int> fullPages;
    for (int pageNumber : contextualFullPriorityPages(context->pageCount, currentPage)) {
        if (usedCharacters >= budget) {
            context->truncated = true;
            break;
        }

        const QString pageText = textForPage(pages, pageNumber);
        if (pageText.isEmpty() || fullPages.contains(pageNumber)) {
            continue;
        }

        const bool appended = appendChunkWithinBudget(&chunks,
                                                      &usedCharacters,
                                                      budget,
                                                      i18n("[Página %1 - texto integral]\n%2", pageNumber + 1, pageText),
                                                      &context->truncated);
        if (appended) {
            fullPages.insert(pageNumber);
            ++context->fullTextPages;
        }
        if (usedCharacters >= budget) {
            break;
        }
    }

    if (usedCharacters < budget) {
        appendChunkWithinBudget(&chunks,
                                &usedCharacters,
                                budget,
                                i18n("[Texto integral complementar]\nAs páginas restantes entram completas apenas enquanto houver espaço no freio de custo."),
                                &context->truncated);
    }

    if (usedCharacters < budget) {
        for (const PageText &page : pages) {
            if (usedCharacters >= budget) {
                context->truncated = true;
                break;
            }
            if (fullPages.contains(page.pageNumber)) {
                continue;
            }

            const bool appended = appendChunkWithinBudget(&chunks,
                                                          &usedCharacters,
                                                          budget,
                                                          i18n("[Página %1 - texto integral complementar]\n%2", page.pageNumber + 1, page.text),
                                                          &context->truncated);
            if (appended) {
                fullPages.insert(page.pageNumber);
                ++context->fullTextPages;
            }
            if (usedCharacters >= budget) {
                break;
            }
        }
    }

    context->contextText = chunks.join(QStringLiteral("\n\n"));
}

}

QString aiContextCacheDirectory()
{
    const QString baseCache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    const QString dir = (baseCache.isEmpty() ? QDir::homePath() + QStringLiteral("/.cache") : baseCache) + QStringLiteral("/okular-ai-context");
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return dir;
}

bool clearAiContextCache(QString *errorText)
{
    const QString cacheDir = aiContextCacheDirectory();
    QDir dir(cacheDir);
    if (!dir.exists()) {
        return true;
    }
    if (dir.removeRecursively()) {
        return true;
    }
    if (errorText) {
        *errorText = i18n("Não foi possível apagar o cache textual em %1.", cacheDir);
    }
    return false;
}

AiDocumentContext buildAiDocumentContext(Okular::Document *document, int currentPage)
{
    AiDocumentContext context;
    if (!document || !document->isOpened()) {
        context.statusText = i18n("Contexto do PDF indisponível: nenhum documento aberto.");
        return context;
    }

    const AiContextSettings settings = readSettings();
    context.contextMode = settings.mode;
    context.pageCount = static_cast<int>(document->pages());
    currentPage = qBound(0, currentPage, qMax(0, context.pageCount - 1));

    if (settings.cacheContextText) {
        purgeAiDataDirectory(aiContextCacheDirectory(), readAiRetentionSettings());
        context.cachePath = cachePathFor(document, settings, currentPage);
        if (loadContextFromCache(context.cachePath, &context)) {
            context.cachePath = cachePathFor(document, settings, currentPage);
            context.statusText = contextStatusText(context);
            return context;
        }
    }

    const int budget = contextCharacterBudget(settings);
    if (settings.mode == QLatin1String("contextual")) {
        const QList<int> pageNumbers = contextualScanPages(context.pageCount, currentPage);
        context.pageScanLimited = pageNumbers.size() < context.pageCount;
        const QList<PageText> pages = collectTextPages(document, pageNumbers, &context);
        if (context.hasText) {
            buildHybridContext(pages, currentPage, budget, &context);
        }
        context.contextCharacters = context.contextText.size();
        context.estimatedInputTokens = (context.contextCharacters + EstimatedCharsPerToken - 1) / EstimatedCharsPerToken;
        context.statusText = contextStatusText(context);
        if (settings.cacheContextText) {
            saveContextToCache(context.cachePath, context);
        }
        return context;
    }

    QStringList chunks;
    int usedCharacters = 0;
    bool reachedBudget = false;

    const QList<int> pages = orderedPages(context.pageCount, currentPage, settings.mode);
    for (int pageNumber : pages) {
        const Okular::Page *page = document->page(pageNumber);
        if (!page) {
            continue;
        }
        if (!page->hasTextPage()) {
            document->requestTextPage(pageNumber);
        }

        const QString pageText = cleanPageText(page->text(nullptr));
        if (pageText.isEmpty()) {
            continue;
        }

        ++context.extractedPages;
        context.totalCharacters += pageText.size();
        context.hasText = true;

        if (reachedBudget) {
            continue;
        }

        const bool appended = appendChunkWithinBudget(&chunks, &usedCharacters, budget, i18n("[Página %1]\n%2", pageNumber + 1, pageText), &context.truncated);
        reachedBudget = (!appended && context.truncated) || usedCharacters >= budget;
    }

    context.contextText = chunks.join(QStringLiteral("\n\n"));
    context.contextCharacters = context.contextText.size();
    context.estimatedInputTokens = (context.contextCharacters + EstimatedCharsPerToken - 1) / EstimatedCharsPerToken;
    context.statusText = contextStatusText(context);
    if (settings.cacheContextText) {
        saveContextToCache(context.cachePath, context);
    }
    return context;
}
