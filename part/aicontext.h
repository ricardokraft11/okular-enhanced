/*
    SPDX-FileCopyrightText: 2026 Ricardo CSC

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_AICONTEXT_H
#define OKULAR_AICONTEXT_H

#include <QString>

namespace Okular
{
class Document;
}

struct AiDocumentContext {
    QString contextMode;
    QString cachePath;
    QString contextText;
    QString statusText;
    int pageCount = 0;
    int extractedPages = 0;
    int totalCharacters = 0;
    int contextCharacters = 0;
    int estimatedInputTokens = 0;
    int summarizedPages = 0;
    int fullTextPages = 0;
    bool loadedFromCache = false;
    bool truncated = false;
    bool hasText = false;
    bool hybridContext = false;
    bool pageScanLimited = false;
};

AiDocumentContext buildAiDocumentContext(Okular::Document *document, int currentPage);
QString aiContextCacheDirectory();
bool clearAiContextCache(QString *errorText = nullptr);

#endif
