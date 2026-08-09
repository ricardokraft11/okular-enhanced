/*
    SPDX-FileCopyrightText: 2004-2005 Enrico Ros <eros.kde@email.it>
    SPDX-FileCopyrightText: 2004-2006 Albert Astals Cid <aacid@kde.org>

    Work sponsored by the LiMux project of the city of Munich:
    SPDX-FileCopyrightText: 2017 Klarälvdalens Datakonsult AB a KDAB Group company <info@kdab.com>

    With portions of code from kpdf/kpdf_pagewidget.cc by:
    SPDX-FileCopyrightText: 2002 Wilco Greven <greven@kde.org>
    SPDX-FileCopyrightText: 2003 Christophe Devriese <Christophe.Devriese@student.kuleuven.ac.be>
    SPDX-FileCopyrightText: 2003 Laurent Montel <montel@kde.org>
    SPDX-FileCopyrightText: 2003 Dirk Mueller <mueller@kde.org>
    SPDX-FileCopyrightText: 2004 James Ots <kde@jamesots.com>
    SPDX-FileCopyrightText: 2011 Jiri Baum - NICTA <jiri@baum.com.au>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "pageview.h"

#include "aichatdialog.h"
#include "aicontext.h"
#include "pdfeditcontroller.h"
#include "pdfeditmodel.h"

// qt/kde includes
#include <QActionGroup>
#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFontDialog>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QFrame>
#include <QGestureEvent>
#include <QGroupBox>
#include <QHash>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QLocale>
#include <QMainWindow>
#include <QMenu>
#include <QMimeData>
#include <QMimeDatabase>
#include <QMimeType>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QScroller>
#include <QScrollerProperties>
#include <QSet>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <KActionCollection>
#include <KActionMenu>
#include <KConfigGroup>
#include <KConfigWatcher>
#include <KIO/CommandLauncherJob>
#include <KIO/JobUiDelegate>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenUrlJob>
#include <KFormat>
#include <KLocalizedString>
#include <KMessageBox>
#include <KParts/MainWindow>
#include <KSelectAction>
#include <KSharedConfig>
#include <KStandardAction>
#include <KStringHandler>
#include <KToggleAction>
#include <KToolBar>
#include <KUriFilter>
#include <QAction>
#include <QDebug>
#include <QIcon>
#include <kio_version.h>
#include <kwidgetsaddons_version.h>

// system includes
#include <algorithm>
#include <array>
#include <cmath>
#include <math.h>
#include <stdlib.h>

// local includes
#include "annotationpopup.h"
#include "annotwindow.h"
#include "colormodemenu.h"
#include "core/annotations.h"
#include "cursorwraphelper.h"
#include "formwidgets.h"
#include "gui/debug_ui.h"
#include "gui/guiutils.h"
#include "gui/pagepainter.h"
#include "gui/priorities.h"
#include "okmenutitle.h"
#include "pageviewannotator.h"
#include "pageviewmouseannotation.h"
#include "pageviewutils.h"
#include "toggleactionmenu.h"
#if HAVE_SPEECH
#include "tts.h"
#endif
#include "core/action.h"
#include "core/audioplayer.h"
#include "core/document_p.h"
#include "core/form.h"
#include "core/generator.h"
#include "core/misc.h"
#include "core/movie.h"
#include "core/page.h"
#include "core/page_p.h"
#include "core/sourcereference.h"
#include "core/tile.h"
#include "core/utils.h"
#include "kleopatraintegration.h"
#include "magnifierview.h"
#include "settings.h"
#include "settings_core.h"
#include "signaturepartutils.h"
#include "url_utils.h"
#include "videowidget.h"

// Without this the code in DocumentPrivate::setDefaultViewMode
// that casts Okular::Generator::PageLayout to View::ViewModeModality data won't work
// Would be possibly better in document.cpp but we can't do it there since Okular::Settings doesn't exist in core
// This is a bit of a missing feature/documentation in what the QVariant in View API mean
static_assert(static_cast<int>(Okular::Generator::PageLayout::SinglePage) == Okular::Settings::EnumViewMode::Single);
static_assert(static_cast<int>(Okular::Generator::PageLayout::TwoPageLeft) == Okular::Settings::EnumViewMode::Facing);
static_assert(static_cast<int>(Okular::Generator::PageLayout::TwoPageRight) == Okular::Settings::EnumViewMode::FacingFirstCentered);

static const int pageflags = PagePainter::Accessibility | PagePainter::EnhanceLinks | PagePainter::EnhanceImages | PagePainter::Highlights | PagePainter::TextSelection | PagePainter::Annotations;

static const std::array<float, 16> kZoomValues {0.12, 0.25, 0.33, 0.50, 0.66, 0.75, 1.00, 1.25, 1.50, 2.00, 4.00, 8.00, 16.00, 25.00, 50.00, 100.00};

static constexpr int kCompactMainToolBarIconSize = 18;
static constexpr int kCompactOrganizerToolBarIconSize = 20;
static constexpr int kPdfEditToolBarIconSize = 20;
static constexpr auto kPdfEditClipboardMimeType = "application/x-okular-pdf-edit-overlays";

enum class PdfEditTool {
    Select,
    Text,
    Rectangle,
    Ellipse,
    Line,
    Whiteout,
    Redaction,
    Image,
};

enum class PdfEditHandle {
    None,
    Move,
    TopLeft,
    Top,
    TopRight,
    Right,
    BottomRight,
    Bottom,
    BottomLeft,
    Left,
};

struct PdfEditGuideLine {
    int page = 1;
    QLineF line;
};

double pdfEditPdfPointToPixelScale(const PageViewItem *pageItem, const QWidget *widget = nullptr)
{
    if (!pageItem || !pageItem->page() || pageItem->page()->height() <= 0.0) {
        return 0.0;
    }

    // Okular::Page dimensions for PDFs are not raw PDF points. The Poppler
    // generator stores them as PDF points converted through the document output
    // DPI: page_points / 72 * dpi. PageViewItem::uncroppedHeight() is the live
    // viewport raster height. Therefore converting a PDF font size in points to
    // Qt viewport pixels needs the extra dpi/72 factor; otherwise the edit-mode
    // preview is too small and the saved Poppler rendering appears to inflate.
    const QWindow *window = widget && widget->window() ? widget->window()->windowHandle() : nullptr;
    double dpiY = Okular::Utils::realDpi(window).height();
    if (!std::isfinite(dpiY) || dpiY <= 0.0) {
        dpiY = 72.0;
    }

    return (static_cast<double>(pageItem->uncroppedHeight()) / pageItem->page()->height()) * (dpiY / 72.0);
}

int pdfEditNormalizeQtFontWeight(int weight)
{
    if (weight <= 0) {
        return QFont::Normal;
    }
    if (weight <= 99) {
        if (weight <= 25) {
            return QFont::Light;
        }
        if (weight >= 75) {
            return QFont::Bold;
        }
        return QFont::Normal;
    }
    return std::clamp(weight, 100, 900);
}

QFont pdfEditQtPreviewFont(const QString &fontFamily, const QString &fontStyleName, int fontWeight, bool italic, bool underline, bool strikeOut, double fontSize, double pointToPixelScale = 0.0)
{
    QFont font(fontFamily.trimmed().isEmpty() ? QStringLiteral("Helvetica") : fontFamily);
    if (!fontStyleName.trimmed().isEmpty()) {
        font.setStyleName(fontStyleName);
    }
    font.setWeight(static_cast<QFont::Weight>(pdfEditNormalizeQtFontWeight(fontWeight)));
    font.setItalic(italic);
    font.setUnderline(underline);
    font.setStrikeOut(strikeOut);
    // Always express the size in pixel units relative to the current page
    // zoom so the Qt preview matches what Poppler will rasterize for the
    // saved PDF. pointSizeF would re-introduce a screen-DPI factor (typically
    // 96/72 = 1.33x, more on misreported HiDPI displays) that the overlay
    // coordinate space does not honour, making text bloom after save.
    const double effectiveSize = fontSize > 0.0 ? fontSize : 18.0;
    const double effectiveScale = pointToPixelScale > 0.0 ? pointToPixelScale : 1.0;
    font.setPixelSize(qMax(1, qRound(effectiveSize * effectiveScale)));
    return font;
}

QFont pdfEditQtPreviewFont(const PdfEditItem &item, const PageViewItem *pageItem = nullptr, const QWidget *widget = nullptr)
{
    return pdfEditQtPreviewFont(item.fontFamily,
                                item.fontStyleName,
                                item.fontWeight,
                                item.fontItalic,
                                item.fontUnderline,
                                item.fontStrikeOut,
                                item.fontSize,
                                pdfEditPdfPointToPixelScale(pageItem, widget));
}

void applyPdfEditInlineTextFont(QTextEdit *editor, const PdfEditItem &item, const PageViewItem *pageItem, const QWidget *widget = nullptr)
{
    if (!editor) {
        return;
    }

    const QFont font = pdfEditQtPreviewFont(item, pageItem, widget);
    editor->setFont(font);
    if (editor->document()) {
        editor->document()->setDefaultFont(font);
        QTextCursor documentCursor(editor->document());
        documentCursor.select(QTextCursor::Document);
        QTextCharFormat format;
        format.setFont(font);
        format.setForeground(item.strokeColor);
        documentCursor.mergeCharFormat(format);
        editor->mergeCurrentCharFormat(format);
    }
}

double pdfEditPreviewFontEmPixels(const QFont &font, double fontSize, double pointToPixelScale)
{
    if (font.pixelSize() > 0) {
        return font.pixelSize();
    }
    const double fallbackFontSize = fontSize > 0.0 ? fontSize : 18.0;
    return fallbackFontSize * (pointToPixelScale > 0.0 ? pointToPixelScale : 1.0);
}

void addPdfEditTextPreviewMetrics(QJsonObject *operation, const PageViewItem *pageItem, const QWidget *widget = nullptr)
{
    if (!operation || !pageItem || operation->value(QStringLiteral("type")).toString().toLower() != QLatin1String("text")) {
        return;
    }

    const double fontSize = operation->value(QStringLiteral("fontSize")).toDouble(18.0);
    const double pointToPixelScale = pdfEditPdfPointToPixelScale(pageItem, widget);
    if (fontSize <= 0.0 || pointToPixelScale <= 0.0) {
        return;
    }

    const QFont font = pdfEditQtPreviewFont(operation->value(QStringLiteral("font")).toString(QStringLiteral("Helvetica")),
                                            operation->value(QStringLiteral("fontStyle")).toString(),
                                            operation->value(QStringLiteral("fontWeight")).toInt(400),
                                            operation->value(QStringLiteral("italic")).toBool(false),
                                            operation->value(QStringLiteral("underline")).toBool(false),
                                            operation->value(QStringLiteral("strikeOut")).toBool(false),
                                            fontSize,
                                            pointToPixelScale);
    const double emPixels = pdfEditPreviewFontEmPixels(font, fontSize, pointToPixelScale);
    if (emPixels <= 0.0) {
        return;
    }

    const QFontMetricsF metrics(font);
    const double ascentRatio = metrics.ascent() / emPixels;
    const double lineHeight = metrics.lineSpacing() * fontSize / emPixels;
    if (std::isfinite(ascentRatio) && ascentRatio > 0.0) {
        operation->insert(QStringLiteral("qtAscentRatio"), qBound(0.40, ascentRatio, 1.60));
    }
    if (std::isfinite(lineHeight) && lineHeight > 0.0) {
        operation->insert(QStringLiteral("lineHeight"), qBound(fontSize * 0.80, lineHeight, fontSize * 2.50));
    }
}

QJsonObject pdfEditOperationsWithPreviewTextMetrics(const QJsonObject &operations, const QList<PageViewItem *> &pageItems, const QWidget *widget = nullptr)
{
    QJsonObject enriched = operations;
    QJsonArray operationArray = enriched.value(QStringLiteral("operations")).toArray();
    for (int index = 0; index < operationArray.size(); ++index) {
        QJsonObject operation = operationArray.at(index).toObject();
        const int pageNumber = operation.value(QStringLiteral("page")).toInt(0);
        const PageViewItem *pageItem = pageItems.value(pageNumber - 1, nullptr);
        addPdfEditTextPreviewMetrics(&operation, pageItem, widget);
        operationArray.replace(index, operation);
    }
    enriched.insert(QStringLiteral("operations"), operationArray);
    return enriched;
}

static Qt::CursorShape cursorForPdfEditHandle(PdfEditHandle handle)
{
    switch (handle) {
    case PdfEditHandle::Move:
        return Qt::OpenHandCursor;
    case PdfEditHandle::TopLeft:
    case PdfEditHandle::BottomRight:
        return Qt::SizeFDiagCursor;
    case PdfEditHandle::TopRight:
    case PdfEditHandle::BottomLeft:
        return Qt::SizeBDiagCursor;
    case PdfEditHandle::Top:
    case PdfEditHandle::Bottom:
        return Qt::SizeVerCursor;
    case PdfEditHandle::Left:
    case PdfEditHandle::Right:
        return Qt::SizeHorCursor;
    case PdfEditHandle::None:
        return Qt::ArrowCursor;
    }
    return Qt::ArrowCursor;
}

static QString pdfEditFallbackKindForOperation(const QJsonObject &operation)
{
    const QString normalized = operation.value(QStringLiteral("type")).toString().trimmed().toLower();
    if (normalized == QLatin1String("visualoriginalobject") || operation.value(QStringLiteral("visualFallback")).toBool(false)) {
        return QStringLiteral("visual");
    }
    if (normalized == QLatin1String("editoriginaltextrebake")) {
        return QStringLiteral("rebake");
    }
    if (normalized == QLatin1String("editoriginaltext") || normalized == QLatin1String("editoriginalshape") || normalized == QLatin1String("deleteoriginalobject")) {
        return QStringLiteral("nativo");
    }
    return QStringLiteral("overlay");
}

static QString pdfEditFormatBytes(qint64 bytes)
{
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    const double kib = static_cast<double>(bytes) / 1024.0;
    if (kib < 1024.0) {
        return QStringLiteral("%1 KiB").arg(kib, 0, 'f', 1);
    }
    return QStringLiteral("%1 MiB").arg(kib / 1024.0, 0, 'f', 1);
}

static void polishToolButton(QToolButton *button, const QSize &iconSize, int minWidth, int maxWidth, int horizontalMargin, int horizontalPadding, int menuButtonWidth)
{
    button->setAutoRaise(true);
    button->setIconSize(iconSize);
    button->setMinimumWidth(minWidth);
    button->setMaximumWidth(maxWidth);
    button->setStyleSheet(QStringLiteral("QToolButton { margin: 0px %1px; padding: 1px %2px; } QToolButton::menu-button { width: %3px; }")
                              .arg(horizontalMargin)
                              .arg(horizontalPadding)
                              .arg(menuButtonWidth));
}

static void applyCompactMainToolBar(KToolBar *toolBar)
{
    if (!toolBar) {
        return;
    }

    const QSize iconSize(kCompactMainToolBarIconSize, kCompactMainToolBarIconSize);
    toolBar->setIconSize(iconSize);
    for (QAction *action : toolBar->actions()) {
        if (action->isSeparator()) {
            continue;
        }

        QWidget *widget = toolBar->widgetForAction(action);
        if (auto *button = qobject_cast<QToolButton *>(widget)) {
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            polishToolButton(button, iconSize, 30, 116, 2, 4, 16);
        } else if (auto *comboBox = qobject_cast<QComboBox *>(widget)) {
            comboBox->setMinimumWidth(80);
            comboBox->setMaximumWidth(118);
            comboBox->setStyleSheet(QStringLiteral("QComboBox { margin: 0px 2px; padding: 1px 4px; }"));
        }
    }
}

enum class PageOrganizerInsertPosition {
    BeforePage,
    AfterPage,
    Beginning,
    End,
};

struct PageOrganizerInsertSource {
    QString path;
    int pageCount = 0;
    QString pageRange;
    int selectedPageCount = 0;
};

struct PageOrganizerInsertPlan {
    QList<PageOrganizerInsertSource> sources;
    PageOrganizerInsertPosition position = PageOrganizerInsertPosition::AfterPage;
    int referencePage = 1;
};

static QString pageOrganizerDefaultRangeForPageCount(int pageCount)
{
    return pageCount <= 1 ? QStringLiteral("1") : QStringLiteral("1-%1").arg(pageCount);
}

static QList<int> parsePageOrganizerPageRange(const QString &rangeText, int pageCount, QString *errorText)
{
    if (pageCount < 1) {
        if (errorText) {
            *errorText = i18n("O PDF de origem não tem páginas.");
        }
        return {};
    }

    QList<int> pages;
    QSet<int> seen;
    const QStringList parts = rangeText.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &rawPart : parts) {
        const QString part = rawPart.trimmed();
        if (part.isEmpty()) {
            continue;
        }

        bool ok = false;
        int startPage = 0;
        int endPage = 0;
        if (part.contains(QLatin1Char('-'))) {
            const QStringList bounds = part.split(QLatin1Char('-'));
            if (bounds.size() != 2) {
                if (errorText) {
                    *errorText = i18n("Intervalo de páginas inválido: %1", part);
                }
                return {};
            }
            startPage = bounds.at(0).trimmed().toInt(&ok);
            if (!ok) {
                if (errorText) {
                    *errorText = i18n("Intervalo de páginas inválido: %1", part);
                }
                return {};
            }
            endPage = bounds.at(1).trimmed().toInt(&ok);
            if (!ok || startPage > endPage) {
                if (errorText) {
                    *errorText = i18n("Intervalo de páginas inválido: %1", part);
                }
                return {};
            }
        } else {
            startPage = part.toInt(&ok);
            if (!ok) {
                if (errorText) {
                    *errorText = i18n("Página inválida: %1", part);
                }
                return {};
            }
            endPage = startPage;
        }

        if (startPage < 1 || endPage > pageCount) {
            if (errorText) {
                *errorText = i18n("O intervalo %1 está fora do PDF de origem, que tem %2 páginas.", part, pageCount);
            }
            return {};
        }

        for (int page = startPage; page <= endPage; ++page) {
            if (!seen.contains(page)) {
                pages.append(page);
                seen.insert(page);
            }
        }
    }

    if (pages.isEmpty()) {
        if (errorText) {
            *errorText = i18n("Informe ao menos uma página de origem.");
        }
    }
    return pages;
}

static int pageOrganizerPdfPageCount(const QString &helper, const QString &pdfPath, QString *errorText)
{
    if (helper.isEmpty()) {
        if (errorText) {
            *errorText = i18n("Helper okular-native-bookmark não encontrado.");
        }
        return 0;
    }

    QProcess process;
    process.setProgram(helper);
    process.setArguments(QStringList() << QStringLiteral("read") << pdfPath);
    process.start();
    if (!process.waitForFinished(30000)) {
        process.kill();
        process.waitForFinished();
        if (errorText) {
            *errorText = i18n("A leitura do PDF de origem demorou demais: %1", pdfPath);
        }
        return 0;
    }
    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (errorText) {
            *errorText = stderrText.isEmpty() ? i18n("Não foi possível ler o PDF de origem: %1", pdfPath) : stderrText;
        }
        return 0;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(process.readAllStandardOutput(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (errorText) {
            *errorText = i18n("O helper retornou uma resposta inválida ao ler %1.", pdfPath);
        }
        return 0;
    }

    const int pageCount = document.object().value(QStringLiteral("page_count")).toInt();
    if (pageCount < 1 && errorText) {
        *errorText = i18n("O PDF de origem não tem páginas: %1", pdfPath);
    }
    return pageCount;
}

static QTableWidgetItem *pageOrganizerInsertTableItem(const QString &text)
{
    auto *item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}

static bool showPageOrganizerInsertFilesDialog(QWidget *parent,
                                               const QString &helper,
                                               const QUrl &initialSourceUrl,
                                               const QString &pdfFilter,
                                               int targetPageCount,
                                               int defaultAnchorPage,
                                               PageOrganizerInsertPlan *plan)
{
    if (!initialSourceUrl.isLocalFile() || !plan) {
        return false;
    }

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("PageOrganizerInsertFilesDialog"));
    dialog.setWindowTitle(i18n("Inserir páginas de arquivo"));
    dialog.resize(780, 540);

    auto *rootLayout = new QVBoxLayout(&dialog);
    auto *topLayout = new QHBoxLayout;
    auto *addFilesButton = new QPushButton(QIcon::fromTheme(QStringLiteral("document-open")), i18n("Adicionar arquivos..."), &dialog);
    auto *totalFilesLabel = new QLabel(&dialog);
    topLayout->addWidget(addFilesButton);
    topLayout->addStretch(1);
    topLayout->addWidget(totalFilesLabel);
    rootLayout->addLayout(topLayout);

    auto *table = new QTableWidget(&dialog);
    table->setColumnCount(6);
    table->setHorizontalHeaderLabels(QStringList() << i18n("Nome") << i18n("Local") << i18n("Tamanho") << i18n("Tipo") << i18n("Adicionado") << i18n("Intervalo"));
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    for (int column = 2; column < table->columnCount(); ++column) {
        table->horizontalHeader()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    }
    rootLayout->addWidget(table, 1);

    auto *listButtonsLayout = new QHBoxLayout;
    auto *moveUpButton = new QPushButton(i18n("Mover para cima"), &dialog);
    auto *moveDownButton = new QPushButton(i18n("Mover para baixo"), &dialog);
    auto *removeButton = new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")), i18n("Remover"), &dialog);
    listButtonsLayout->addWidget(moveUpButton);
    listButtonsLayout->addWidget(moveDownButton);
    listButtonsLayout->addWidget(removeButton);
    listButtonsLayout->addStretch(1);
    rootLayout->addLayout(listButtonsLayout);

    auto *optionsLayout = new QHBoxLayout;
    auto *sourceGroup = new QGroupBox(i18n("Selecionar páginas de origem"), &dialog);
    auto *sourceLayout = new QFormLayout(sourceGroup);
    auto *sourcePagesEdit = new QLineEdit(sourceGroup);
    auto *sourcePagesTotalLabel = new QLabel(sourceGroup);
    auto *sourcePagesRow = new QHBoxLayout;
    sourcePagesRow->addWidget(sourcePagesEdit);
    sourcePagesRow->addWidget(sourcePagesTotalLabel);
    sourceLayout->addRow(i18n("Páginas:"), sourcePagesRow);
    auto *sampleLabel = new QLabel(i18n("Exemplo: 1,5-9,12"), sourceGroup);
    sampleLabel->setStyleSheet(QStringLiteral("color: palette(mid);"));
    sourceLayout->addRow(QString(), sampleLabel);
    optionsLayout->addWidget(sourceGroup, 1);

    auto *insertGroup = new QGroupBox(i18n("Inserir em"), &dialog);
    auto *insertLayout = new QVBoxLayout(insertGroup);
    auto *beforePageButton = new QRadioButton(i18n("Antes da página"), insertGroup);
    auto *afterPageButton = new QRadioButton(i18n("Depois da página"), insertGroup);
    auto *beginningButton = new QRadioButton(i18n("Início do documento"), insertGroup);
    auto *endButton = new QRadioButton(i18n("Fim do documento"), insertGroup);
    auto *beforeSpinBox = new QSpinBox(insertGroup);
    auto *afterSpinBox = new QSpinBox(insertGroup);
    beforeSpinBox->setRange(1, qMax(1, targetPageCount));
    afterSpinBox->setRange(1, qMax(1, targetPageCount));
    beforeSpinBox->setValue(qBound(1, defaultAnchorPage, qMax(1, targetPageCount)));
    afterSpinBox->setValue(qBound(1, defaultAnchorPage, qMax(1, targetPageCount)));

    auto addInsertPageRow = [targetPageCount, insertLayout](QRadioButton *button, QSpinBox *spinBox) {
        auto *row = new QHBoxLayout;
        row->addWidget(button);
        row->addWidget(spinBox);
        row->addWidget(new QLabel(i18n("de %1", targetPageCount)));
        row->addStretch(1);
        insertLayout->addLayout(row);
    };
    addInsertPageRow(beforePageButton, beforeSpinBox);
    addInsertPageRow(afterPageButton, afterSpinBox);
    insertLayout->addWidget(beginningButton);
    insertLayout->addWidget(endButton);
    afterPageButton->setChecked(true);
    optionsLayout->addWidget(insertGroup, 1);
    rootLayout->addLayout(optionsLayout);

    auto *previewCheckBox = new QCheckBox(i18n("Mostrar prévia"), &dialog);
    auto *previewLabel = new QLabel(&dialog);
    previewLabel->setFrameShape(QFrame::StyledPanel);
    previewLabel->setWordWrap(true);
    previewLabel->setVisible(false);
    rootLayout->addWidget(previewCheckBox);
    rootLayout->addWidget(previewLabel);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    rootLayout->addWidget(buttonBox);
    auto *okButton = buttonBox->button(QDialogButtonBox::Ok);

    const auto updateTotalFilesLabel = [&] {
        totalFilesLabel->setText(i18np("Total: 1 arquivo", "Total: %1 arquivos", table->rowCount()));
    };

    const auto currentRowPageCount = [&]() -> int {
        const int row = table->currentRow();
        if (row < 0) {
            return 0;
        }
        return table->item(row, 0)->data(Qt::UserRole + 1).toInt();
    };

    const auto updatePreview = [&] {
        if (!previewCheckBox->isChecked()) {
            previewLabel->setVisible(false);
            return;
        }
        previewLabel->setVisible(true);
        int totalInsertedPages = 0;
        QStringList fileLabels;
        for (int row = 0; row < table->rowCount(); ++row) {
            QString errorText;
            const QList<int> pages = parsePageOrganizerPageRange(table->item(row, 5)->text(), table->item(row, 0)->data(Qt::UserRole + 1).toInt(), &errorText);
            totalInsertedPages += pages.size();
            fileLabels << i18n("%1 (%2 páginas)", table->item(row, 0)->text(), pages.size());
        }

        QString positionText;
        if (beforePageButton->isChecked()) {
            positionText = i18n("antes da página %1", beforeSpinBox->value());
        } else if (afterPageButton->isChecked()) {
            positionText = i18n("depois da página %1", afterSpinBox->value());
        } else if (beginningButton->isChecked()) {
            positionText = i18n("no início do documento");
        } else {
            positionText = i18n("no fim do documento");
        }

        previewLabel->setText(i18np("Prévia: inserir 1 página %2 a partir de %3.",
                                    "Prévia: inserir %1 páginas %2 a partir de %3.",
                                    totalInsertedPages,
                                    positionText,
                                    fileLabels.join(i18nc("separator between PDF file names", ", "))));
    };

    const auto updateSourceEditorsFromCurrentRow = [&] {
        const int row = table->currentRow();
        const bool hasRow = row >= 0;
        sourcePagesEdit->setEnabled(hasRow);
        if (!hasRow) {
            sourcePagesEdit->clear();
            sourcePagesTotalLabel->clear();
            return;
        }
        sourcePagesEdit->setText(table->item(row, 5)->text());
        sourcePagesTotalLabel->setText(i18n("de %1", currentRowPageCount()));
    };

    const auto updateButtons = [&] {
        const int row = table->currentRow();
        const bool hasRow = row >= 0;
        moveUpButton->setEnabled(hasRow && row > 0);
        moveDownButton->setEnabled(hasRow && row + 1 < table->rowCount());
        removeButton->setEnabled(hasRow);
        okButton->setEnabled(table->rowCount() > 0);
        updateTotalFilesLabel();
        updatePreview();
    };

    const auto addSourcePath = [&](const QString &path) {
        QString errorText;
        const int pageCount = pageOrganizerPdfPageCount(helper, path, &errorText);
        if (pageCount < 1) {
            KMessageBox::error(&dialog, errorText, i18n("Não foi possível adicionar PDF"));
            return;
        }

        const QFileInfo fileInfo(path);
        const QMimeDatabase mimeDatabase;
        const int row = table->rowCount();
        table->insertRow(row);
        auto *nameItem = pageOrganizerInsertTableItem(fileInfo.fileName());
        nameItem->setData(Qt::UserRole, path);
        nameItem->setData(Qt::UserRole + 1, pageCount);
        table->setItem(row, 0, nameItem);
        table->setItem(row, 1, pageOrganizerInsertTableItem(QDir::toNativeSeparators(fileInfo.absolutePath())));
        table->setItem(row, 2, pageOrganizerInsertTableItem(KFormat().formatByteSize(fileInfo.size())));
        table->setItem(row, 3, pageOrganizerInsertTableItem(mimeDatabase.mimeTypeForFile(fileInfo).comment()));
        table->setItem(row, 4, pageOrganizerInsertTableItem(QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat)));
        table->setItem(row, 5, pageOrganizerInsertTableItem(pageOrganizerDefaultRangeForPageCount(pageCount)));
        table->setCurrentCell(row, 0);
        updateSourceEditorsFromCurrentRow();
        updateButtons();
    };

    const auto addSourceUrls = [&](const QList<QUrl> &urls) {
        for (const QUrl &url : urls) {
            if (url.isLocalFile()) {
                addSourcePath(url.toLocalFile());
            }
        }
    };

    const auto commitSourceRangeForCurrentRow = [&]() -> bool {
        const int row = table->currentRow();
        if (row < 0) {
            return false;
        }
        QString errorText;
        const QList<int> pages = parsePageOrganizerPageRange(sourcePagesEdit->text(), currentRowPageCount(), &errorText);
        if (pages.isEmpty()) {
            KMessageBox::error(&dialog, errorText, i18n("Intervalo de páginas inválido"));
            sourcePagesEdit->setFocus();
            return false;
        }
        table->item(row, 5)->setText(sourcePagesEdit->text().trimmed());
        updatePreview();
        return true;
    };

    const auto moveRow = [&](int fromRow, int toRow) {
        if (fromRow < 0 || toRow < 0 || fromRow >= table->rowCount() || toRow >= table->rowCount() || fromRow == toRow) {
            return;
        }
        QList<QTableWidgetItem *> items;
        for (int column = 0; column < table->columnCount(); ++column) {
            items.append(table->takeItem(fromRow, column));
        }
        table->removeRow(fromRow);
        table->insertRow(toRow);
        for (int column = 0; column < items.size(); ++column) {
            table->setItem(toRow, column, items.at(column));
        }
        table->setCurrentCell(toRow, 0);
        updateSourceEditorsFromCurrentRow();
        updateButtons();
    };

    QObject::connect(addFilesButton, &QPushButton::clicked, &dialog, [&] {
        const QList<QUrl> urls = QFileDialog::getOpenFileUrls(&dialog, i18n("Adicionar arquivos PDF"), QUrl(), pdfFilter);
        addSourceUrls(urls);
    });
    QObject::connect(table, &QTableWidget::currentCellChanged, &dialog, [&] {
        updateSourceEditorsFromCurrentRow();
        updateButtons();
    });
    QObject::connect(sourcePagesEdit, &QLineEdit::textChanged, &dialog, [&](const QString &text) {
        const int row = table->currentRow();
        if (row >= 0 && sourcePagesEdit->isEnabled()) {
            table->item(row, 5)->setText(text.trimmed());
            updatePreview();
        }
    });
    QObject::connect(moveUpButton, &QPushButton::clicked, &dialog, [&] {
        moveRow(table->currentRow(), table->currentRow() - 1);
    });
    QObject::connect(moveDownButton, &QPushButton::clicked, &dialog, [&] {
        moveRow(table->currentRow(), table->currentRow() + 1);
    });
    QObject::connect(removeButton, &QPushButton::clicked, &dialog, [&] {
        const int row = table->currentRow();
        if (row >= 0) {
            table->removeRow(row);
            table->setCurrentCell(qMin(row, table->rowCount() - 1), 0);
            updateSourceEditorsFromCurrentRow();
            updateButtons();
        }
    });
    const auto updateInsertPageControls = [&] {
        beforeSpinBox->setEnabled(beforePageButton->isChecked());
        afterSpinBox->setEnabled(afterPageButton->isChecked());
        updatePreview();
    };
    QObject::connect(beforePageButton, &QRadioButton::toggled, &dialog, updateInsertPageControls);
    QObject::connect(afterPageButton, &QRadioButton::toggled, &dialog, updateInsertPageControls);
    QObject::connect(beginningButton, &QRadioButton::toggled, &dialog, updatePreview);
    QObject::connect(endButton, &QRadioButton::toggled, &dialog, updatePreview);
    QObject::connect(beforeSpinBox, qOverload<int>(&QSpinBox::valueChanged), &dialog, updatePreview);
    QObject::connect(afterSpinBox, qOverload<int>(&QSpinBox::valueChanged), &dialog, updatePreview);
    QObject::connect(previewCheckBox, &QCheckBox::toggled, &dialog, updatePreview);
    QObject::connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttonBox, &QDialogButtonBox::accepted, &dialog, [&] {
        if (table->rowCount() < 1) {
            KMessageBox::error(&dialog, i18n("Adicione ao menos um PDF de origem."), i18n("Inserir páginas"));
            return;
        }
        if (table->currentRow() >= 0 && !commitSourceRangeForCurrentRow()) {
            return;
        }

        PageOrganizerInsertPlan candidate;
        if (beforePageButton->isChecked()) {
            candidate.position = PageOrganizerInsertPosition::BeforePage;
            candidate.referencePage = beforeSpinBox->value();
        } else if (afterPageButton->isChecked()) {
            candidate.position = PageOrganizerInsertPosition::AfterPage;
            candidate.referencePage = afterSpinBox->value();
        } else if (beginningButton->isChecked()) {
            candidate.position = PageOrganizerInsertPosition::Beginning;
            candidate.referencePage = 0;
        } else {
            candidate.position = PageOrganizerInsertPosition::End;
            candidate.referencePage = targetPageCount;
        }

        for (int row = 0; row < table->rowCount(); ++row) {
            PageOrganizerInsertSource source;
            source.path = table->item(row, 0)->data(Qt::UserRole).toString();
            source.pageCount = table->item(row, 0)->data(Qt::UserRole + 1).toInt();
            source.pageRange = table->item(row, 5)->text();
            QString errorText;
            const QList<int> pages = parsePageOrganizerPageRange(source.pageRange, source.pageCount, &errorText);
            if (pages.isEmpty()) {
                KMessageBox::error(&dialog, i18n("%1: %2", table->item(row, 0)->text(), errorText), i18n("Intervalo de páginas inválido"));
                table->setCurrentCell(row, 0);
                updateSourceEditorsFromCurrentRow();
                sourcePagesEdit->setFocus();
                return;
            }
            source.selectedPageCount = pages.size();
            candidate.sources.append(source);
        }

        *plan = candidate;
        dialog.accept();
    });

    addSourcePath(initialSourceUrl.toLocalFile());
    updateSourceEditorsFromCurrentRow();
    updateInsertPageControls();
    updateButtons();

    return dialog.exec() == QDialog::Accepted;
}

// This is the length of the text that will be shown when the user is searching for a specific piece of text.
static const int searchTextPreviewLength = 21;

// When following a link, only a preview of this length will be used to set the text of the action.
static const int linkTextPreviewLength = 30;

static bool isLocalPdfUrl(const QUrl &url, QString *localPath = nullptr)
{
    if (!url.isLocalFile()) {
        return false;
    }

    const QString path = url.toLocalFile();
    const QMimeType mimeType = QMimeDatabase().mimeTypeForFile(path);
    if (!mimeType.inherits(QStringLiteral("application/pdf"))) {
        return false;
    }

    if (localPath) {
        *localPath = path;
    }
    return true;
}

static inline double normClamp(double value, double def)
{
    return (value < 0.0 || value > 1.0) ? def : value;
}

struct TableSelectionPart {
    PageViewItem *item;
    Okular::NormalizedRect rectInItem;
    Okular::NormalizedRect rectInSelection;

    TableSelectionPart(PageViewItem *item_p, const Okular::NormalizedRect &rectInItem_p, const Okular::NormalizedRect &rectInSelection_p);
};

TableSelectionPart::TableSelectionPart(PageViewItem *item_p, const Okular::NormalizedRect &rectInItem_p, const Okular::NormalizedRect &rectInSelection_p)
    : item(item_p)
    , rectInItem(rectInItem_p)
    , rectInSelection(rectInSelection_p)
{
}

// structure used internally by PageView for data storage
class PageViewPrivate
{
public:
    explicit PageViewPrivate(PageView *qq);

    FormWidgetsController *formWidgetsController();
#if HAVE_SPEECH
    OkularTTS *tts();
#endif
    QString selectedText() const;

    // the document, pageviewItems and the 'visible cache'
    PageView *q;
    Okular::Document *document = nullptr;
    QList<PageViewItem *> items;
    QList<PageViewItem *> visibleItems;
    MagnifierView *magnifierView = nullptr;

    // view layout (columns in Settings), zoom and mouse
    PageView::ZoomMode zoomMode = PageView::ZoomFitWidth;
    float zoomFactor = 1.0;
    QPoint mouseGrabOffset;
    QPointF mousePressPos;
    QPointF mouseSelectPos;
    QPointF previousMouseMovePos;
    qreal mouseMidLastY = 0.0;
    bool mouseSelecting = false;
    QRect mouseSelectionRect;
    QColor mouseSelectionColor;
    bool mouseTextSelecting = false;
    QSet<int> pagesWithTextSelection;
    bool mouseOnRect = false;
    int mouseMode = 0;
    MouseAnnotation *mouseAnnotation = nullptr;

    // table selection
    QList<double> tableSelectionCols;
    QList<double> tableSelectionRows;
    QList<TableSelectionPart> tableSelectionParts;
    bool tableDividersGuessed = false;

    int lastSourceLocationViewportPageNumber = -1;
    double lastSourceLocationViewportNormalizedX = 0.0;
    double lastSourceLocationViewportNormalizedY = 0.0;
    int singlePageWheelAccumulatedDelta = 0;

    // for everything except PgUp/PgDn and scroll to arbitrary locations
    const int baseShortScrollDuration = 100;
    int currentShortScrollDuration = baseShortScrollDuration;
    // for PgUp/PgDn and scroll to arbitrary locations
    const int baseLongScrollDuration = baseShortScrollDuration * 2;
    int currentLongScrollDuration = baseLongScrollDuration;

    // auto scroll
    int scrollIncrement = 0;
    QTimer *autoScrollTimer = nullptr;
    // annotations
    PageViewAnnotator *annotator = nullptr;
    // text annotation dialogs list
    QSet<AnnotWindow *> m_annowindows;
    // other stuff
    QTimer *delayResizeEventTimer = nullptr;
    bool dirtyLayout = false;
    bool blockViewport = false;               // prevents changes to viewport
    bool blockPixmapsRequest = false;         // prevent pixmap requests
    PageViewMessage *messageWindow = nullptr; // in pageviewutils.h
    bool m_formsVisible = false;
    FormWidgetsController *formsWidgetController = nullptr;
#if HAVE_SPEECH
    OkularTTS *m_tts = nullptr;
#endif
    QTimer *refreshTimer = nullptr;
    QSet<int> refreshPages;

    // bbox state for Trim to Selection mode
    Okular::NormalizedRect trimBoundingBox;

    // infinite resizing loop prevention
    bool verticalScrollBarVisible = false;
    bool horizontalScrollBarVisible = false;

    // drag scroll
    QPoint dragScrollVector;
    QTimer dragScrollTimer;

    // left click depress
    QTimer leftClickTimer;

    // actions
    QAction *aRotateClockwise = nullptr;
    QAction *aRotateCounterClockwise = nullptr;
    QAction *aRotateOriginal = nullptr;
    KActionMenu *aTrimMode = nullptr;
    KToggleAction *aTrimMargins = nullptr;
    KToggleAction *aReadingDirection = nullptr;
    QAction *aMouseNormal = nullptr;
    QAction *aMouseZoom = nullptr;
    QAction *aMouseSelect = nullptr;
    QAction *aMouseTextSelect = nullptr;
    QAction *aMouseTableSelect = nullptr;
    QAction *aMouseMagnifier = nullptr;
    KToggleAction *aTrimToSelection = nullptr;
    QAction *aSignature = nullptr;
    KSelectAction *aZoom = nullptr;
    QAction *aZoomIn = nullptr;
    QAction *aZoomOut = nullptr;
    QAction *aZoomActual = nullptr;
    KToggleAction *aZoomFitWidth = nullptr;
    KToggleAction *aZoomFitPage = nullptr;
    KToggleAction *aZoomAutoFit = nullptr;
    KActionMenu *aViewModeMenu = nullptr;
    QActionGroup *viewModeActionGroup = nullptr;
    ColorModeMenu *aColorModeMenu = nullptr;
    KToggleAction *aViewContinuous = nullptr;
    QAction *aPrevAction = nullptr;
    KToggleAction *aToggleForms = nullptr;
    QAction *aSpeakDoc = nullptr;
    QAction *aSpeakDocFromPage = nullptr;
    QAction *aSpeakPage = nullptr;
    QAction *aSpeakStop = nullptr;
    QAction *aSpeakPauseResume = nullptr;
    QAction *nativeBookmarkAction = nullptr;
    QAction *pageOrganizerDashboardAction = nullptr;
    QAction *pageOrganizerReturnAction = nullptr;
    KActionMenu *pageOrganizerInsertMenu = nullptr;
    QAction *pageOrganizerDeleteAction = nullptr;
    QAction *pageOrganizerExtractAction = nullptr;
    QAction *pageOrganizerRotateLeftAction = nullptr;
    QAction *pageOrganizerRotateRightAction = nullptr;
    QList<QAction *> pageOrganizerPdfActions;
    QList<QAction *> pageOrganizerSelectionActions;
    QList<QAction *> pageOrganizerPlaceholderActions;
    bool pageOrganizerMode = false;
    int pageOrganizerPreviousViewMode = Okular::Settings::EnumViewMode::Single;
    bool pageOrganizerPreviousContinuousMode = true;
    PageView::ZoomMode pageOrganizerPreviousZoomMode = PageView::ZoomFitWidth;
    float pageOrganizerPreviousZoomFactor = 1.0;
    bool pageOrganizerPreviousAnnotationToolBarVisible = false;
    bool pageOrganizerPreviousQuickAnnotationToolBarVisible = false;
    bool pageOrganizerSavedToolBarVisibility = false;
    int pageOrganizerDragSourcePage = -1;
    int pageOrganizerDropTargetPage = -1;
    int pageOrganizerLastSelectedPage = -1;
    int pageOrganizerActivePage = -1;
    bool pageOrganizerMarqueeSelecting = false;
    bool pageOrganizerMarqueeAddToSelection = false;
    QPoint pageOrganizerMarqueeStart;
    QSet<int> pageOrganizerMarqueeBaseSelection;
    QSet<int> pageOrganizerSelectedPages;
    QHash<QString, QString> pageOrganizerOriginalBackups;
    QAction *pdfEditDashboardAction = nullptr;
    QAction *pdfEditReturnAction = nullptr;
    QAction *pdfEditSelectAction = nullptr;
    QAction *pdfEditTextAction = nullptr;
    QAction *pdfEditRectangleAction = nullptr;
    QAction *pdfEditEllipseAction = nullptr;
    QAction *pdfEditLineAction = nullptr;
    QAction *pdfEditWhiteoutAction = nullptr;
    QAction *pdfEditRedactionAction = nullptr;
    QAction *pdfEditImageAction = nullptr;
    QAction *pdfEditApplyAction = nullptr;
    QAction *pdfEditDeleteAction = nullptr;
    QAction *pdfEditReplaceImageAction = nullptr;
    QAction *pdfEditConvertToOverlayAction = nullptr;
    QAction *pdfEditDuplicateAction = nullptr;
    QAction *pdfEditSelectAllAction = nullptr;
    QAction *pdfEditCopyAction = nullptr;
    QAction *pdfEditPasteAction = nullptr;
    QAction *pdfEditPendingAction = nullptr;
    QAction *pdfEditDiagnosticsAction = nullptr;
    QAction *pdfEditUndoAction = nullptr;
    QAction *pdfEditRedoAction = nullptr;
    QAction *pdfEditEditTextAction = nullptr;
    QAction *pdfEditFontAction = nullptr;
    QAction *pdfEditIncreaseFontAction = nullptr;
    QAction *pdfEditDecreaseFontAction = nullptr;
    QAction *pdfEditStrokeColorAction = nullptr;
    QAction *pdfEditFillColorAction = nullptr;
    QAction *pdfEditLineWidthAction = nullptr;
    QAction *pdfEditBringFrontAction = nullptr;
    QAction *pdfEditSendBackAction = nullptr;
    QAction *pdfEditGroupAction = nullptr;
    QAction *pdfEditUngroupAction = nullptr;
    QAction *pdfEditSavePresetAction = nullptr;
    KActionMenu *pdfEditPresetMenu = nullptr;
    QAction *pdfEditDiscardAllAction = nullptr;
    QActionGroup *pdfEditToolGroup = nullptr;
    QList<QAction *> pdfEditDocumentActions;
    bool pdfEditMode = false;
    int pdfEditPreviousViewMode = Okular::Settings::EnumViewMode::Single;
    bool pdfEditPreviousContinuousMode = true;
    PageView::ZoomMode pdfEditPreviousZoomMode = PageView::ZoomFitWidth;
    float pdfEditPreviousZoomFactor = 1.0;
    PdfEditTool pdfEditTool = PdfEditTool::Select;
    PdfEditModel pdfEditModel;
    PdfEditController pdfEditController;
    QSet<int> pdfEditInspectedPages;
    QSet<int> pdfEditInspectionFailedPages;
    QSet<int> pdfEditInspectionQueuedPages;
    QList<int> pdfEditInspectionQueue;
    QTimer *pdfEditInspectionTimer = nullptr;
    QPointer<QProcess> pdfEditInspectionProcess;
    int pdfEditInspectionActivePage = 0;
    QString pdfEditInspectionActivePath;
    bool pdfEditDragging = false;
    bool pdfEditPendingNotified = false;
    bool pdfEditInspectionWarningShown = false;
    PdfEditHandle pdfEditDragHandle = PdfEditHandle::None;
    QPointF pdfEditLastNormalizedPoint;
    QPointF pdfEditDragStartNormalizedPoint;
    QRectF pdfEditDragOriginalRect;
    QList<PdfEditGuideLine> pdfEditSnapGuides;
    QPointer<QTextEdit> pdfEditInlineTextEdit;
    int pdfEditInlineTextItemId = 0;
    QString pdfEditInlineOriginalText;
    bool pdfEditInlineNewItem = false;
    QString pdfEditDefaultTextFontFamily = QStringLiteral("Helvetica");
    QString pdfEditDefaultTextFontStyleName;
    int pdfEditDefaultTextFontWeight = QFont::Normal;
    bool pdfEditDefaultTextFontItalic = false;
    bool pdfEditDefaultTextFontUnderline = false;
    bool pdfEditDefaultTextFontStrikeOut = false;
    double pdfEditDefaultTextFontSize = 18.0;
    QColor pdfEditDefaultTextColor = QColor(Qt::black);
    QFrame *pdfEditTextFormatPanel = nullptr;
    QToolButton *pdfEditTextFormatPanelToggleButton = nullptr;
    bool pdfEditTextFormatPanelCollapsed = false;
    QFontComboBox *pdfEditTextFormatFamilyCombo = nullptr;
    QDoubleSpinBox *pdfEditTextFormatSizeSpin = nullptr;
    QToolButton *pdfEditTextFormatColorButton = nullptr;
    QToolButton *pdfEditTextFormatBoldButton = nullptr;
    QToolButton *pdfEditTextFormatItalicButton = nullptr;
    QToolButton *pdfEditTextFormatUnderlineButton = nullptr;
    QToolButton *pdfEditTextFormatStrikeButton = nullptr;
    QList<QWidget *> pdfEditTextFormatPlaceholders;
    bool pdfEditTextFormatPanelUpdating = false;
    QFrame *pdfEditPendingPanel = nullptr;
    QLabel *pdfEditPendingLabel = nullptr;
    QFrame *pdfEditDiagnosticsPanel = nullptr;
    QLabel *pdfEditDiagnosticsLabel = nullptr;
    QString pdfEditDiagnosticsCachedText;
    QDateTime pdfEditDiagnosticsCachedAt;
    QList<QAction *> aiChatActions;
    KActionCollection *actionCollection = nullptr;
    QActionGroup *mouseModeActionGroup = nullptr;
    ToggleActionMenu *aMouseModeMenu = nullptr;
    QAction *aFitWindowToPage = nullptr;

    int setting_viewCols = 0;
    bool rtl_Mode = false;
    // Keep track of whether tablet pen is currently pressed down
    bool penDown = false;

    // Keep track of mouse over link object
    const Okular::ObjectRect *mouseOverLinkObject = nullptr;

    QScroller *scroller = nullptr;

    bool pinchZoomActive = false;
    // The remaining scroll from the previous zoom event
    QPointF remainingScroll;
    SignaturePartUtils::SigningInformation signingInfo;
#if HAVE_NEW_SIGNATURE_API
    Okular::SignatureAnnotation *signatureAnnotation = nullptr;
#endif
};

PageViewPrivate::PageViewPrivate(PageView *qq)
    : q(qq)
{
}

FormWidgetsController *PageViewPrivate::formWidgetsController()
{
    if (!formsWidgetController) {
        formsWidgetController = new FormWidgetsController(document);
        QObject::connect(formsWidgetController, &FormWidgetsController::changed, q, &PageView::slotFormChanged);
        QObject::connect(formsWidgetController, &FormWidgetsController::action, q, &PageView::slotAction);
        QObject::connect(formsWidgetController, &FormWidgetsController::mouseAction, q, &PageView::slotMouseAction);
    }

    return formsWidgetController;
}

#if HAVE_SPEECH
OkularTTS *PageViewPrivate::tts()
{
    if (!m_tts) {
        m_tts = new OkularTTS(q);
        if (aSpeakStop) {
            QObject::connect(m_tts, &OkularTTS::canPauseOrResume, aSpeakStop, &QAction::setEnabled);
        }

        if (aSpeakPauseResume) {
            QObject::connect(m_tts, &OkularTTS::canPauseOrResume, aSpeakPauseResume, &QAction::setEnabled);
        }
    }

    return m_tts;
}
#endif

/* PageView. What's in this file? -> quick overview.
 * Code weight (in rows) and meaning:
 *  160 - constructor and creating actions plus their connected slots (empty stuff)
 *  70  - DocumentObserver inherited methodes (important)
 *  550 - events: mouse, keyboard, drag
 *  170 - slotRelayoutPages: set contents of the scrollview on continuous/single modes
 *  100 - zoom: zooming pages in different ways, keeping update the toolbar actions, etc..
 *  other misc functions: only slotRequestVisiblePixmaps and pickItemOnPoint noticeable,
 * and many insignificant stuff like this comment :-)
 */
PageView::PageView(QWidget *parent, Okular::Document *document)
    : QAbstractScrollArea(parent)
    , Okular::View(QStringLiteral("PageView"))
{
    // create and initialize private storage structure
    d = new PageViewPrivate(this);
    d->document = document;
    d->mouseMode = Okular::Settings::mouseMode();
    d->mouseAnnotation = new MouseAnnotation(this, document);
    d->messageWindow = new PageViewMessage(this);
    d->setting_viewCols = Okular::Settings::viewColumns();
    d->rtl_Mode = Okular::Settings::rtlReadingDirection();

    d->trimBoundingBox = Okular::NormalizedRect(); // Null box

    switch (Okular::Settings::zoomMode()) {
    case 0: {
        d->zoomFactor = 1;
        d->zoomMode = PageView::ZoomFixed;
        break;
    }
    case 1: {
        d->zoomMode = PageView::ZoomFitWidth;
        break;
    }
    case 2: {
        d->zoomMode = PageView::ZoomFitPage;
        break;
    }
    case 3: {
        d->zoomMode = PageView::ZoomFitAuto;
        break;
    }
    case 4: {
        d->zoomMode = PageView::ZoomFixed;
        d->zoomFactor = Okular::Settings::customZoomFactor() / 100.0;
        break;
    }
    }

    connect(Okular::Settings::self(), &Okular::Settings::viewContinuousChanged, this, [=, this]() {
        if (d->aViewContinuous && !d->document->isOpened()) {
            d->aViewContinuous->setChecked(Okular::Settings::viewContinuous());
        }
    });

    d->delayResizeEventTimer = new QTimer(this);
    d->delayResizeEventTimer->setSingleShot(true);
    d->delayResizeEventTimer->setObjectName(QStringLiteral("delayResizeEventTimer"));
    connect(d->delayResizeEventTimer, &QTimer::timeout, this, &PageView::delayedResizeEvent);

    d->pdfEditInspectionTimer = new QTimer(this);
    d->pdfEditInspectionTimer->setSingleShot(true);
    d->pdfEditInspectionTimer->setObjectName(QStringLiteral("pdfEditInspectionTimer"));
    connect(d->pdfEditInspectionTimer, &QTimer::timeout, this, &PageView::startNextPdfEditInspection);

    setFrameStyle(QFrame::NoFrame);

    setAttribute(Qt::WA_StaticContents);

    setObjectName(QStringLiteral("okular::pageView"));

    // viewport setup: setup focus, and track mouse
    viewport()->setFocusProxy(this);
    viewport()->setFocusPolicy(Qt::StrongFocus);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    viewport()->setAttribute(Qt::WA_NoSystemBackground);
    viewport()->setMouseTracking(true);
    viewport()->setAutoFillBackground(false);

    d->scroller = QScroller::scroller(viewport());

    QScrollerProperties prop;
    prop.setScrollMetric(QScrollerProperties::DecelerationFactor, 0.3);
    prop.setScrollMetric(QScrollerProperties::MaximumVelocity, 1);
    prop.setScrollMetric(QScrollerProperties::AcceleratingFlickMaximumTime, 0.2); // Workaround for QTBUG-88249 (non-flick gestures recognized as accelerating flick)
    prop.setScrollMetric(QScrollerProperties::HorizontalOvershootPolicy, QScrollerProperties::OvershootAlwaysOff);
    prop.setScrollMetric(QScrollerProperties::VerticalOvershootPolicy, QScrollerProperties::OvershootAlwaysOff);
    prop.setScrollMetric(QScrollerProperties::DragStartDistance, 0.0);
    d->scroller->setScrollerProperties(prop);

    connect(d->scroller, &QScroller::stateChanged, this, [this](QScroller::State s) { slotRequestVisiblePixmaps(s); });

    // the apparently "magic" value of 20 is the same used internally in QScrollArea
    verticalScrollBar()->setCursor(Qt::ArrowCursor);
    verticalScrollBar()->setSingleStep(20);
    horizontalScrollBar()->setCursor(Qt::ArrowCursor);
    horizontalScrollBar()->setSingleStep(20);

    // make the smooth scroll animation durations respect the global animation
    // scale
    KConfigWatcher::Ptr animationSpeedWatcher = KConfigWatcher::create(KSharedConfig::openConfig());
    connect(animationSpeedWatcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group, const QByteArrayList &names) {
        if (group.name() == QLatin1String("KDE") && names.contains(QByteArrayLiteral("AnimationDurationFactor"))) {
            PageView::updateSmoothScrollAnimationSpeed();
        }
    });

    // connect the padding of the viewport to pixmaps requests
    connect(horizontalScrollBar(), &QAbstractSlider::valueChanged, this, &PageView::slotRequestVisiblePixmaps);
    connect(verticalScrollBar(), &QAbstractSlider::valueChanged, this, &PageView::slotRequestVisiblePixmaps);

    // Keep the scroller in sync with user input on the scrollbars.
    // QAbstractSlider::sliderMoved() and sliderReleased are the intuitive signals,
    // but are only emitted when the “slider is down”, i. e. not when the user scrolls on the scrollbar.
    // QAbstractSlider::actionTriggered() is emitted in all user input cases,
    // but before the value() changes, so we need queued connection here.
    auto update_scroller = [=, this]() {
        d->scroller->scrollTo(QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value()), 0); // sync scroller with scrollbar
    };
    connect(verticalScrollBar(), &QAbstractSlider::actionTriggered, this, update_scroller, Qt::QueuedConnection);
    connect(horizontalScrollBar(), &QAbstractSlider::actionTriggered, this, update_scroller, Qt::QueuedConnection);

    connect(&d->dragScrollTimer, &QTimer::timeout, this, &PageView::slotDragScroll);

    d->leftClickTimer.setSingleShot(true);
    connect(&d->leftClickTimer, &QTimer::timeout, this, &PageView::slotShowSizeAllCursor);

    // set a corner button to resize the view to the page size
    //    QPushButton * resizeButton = new QPushButton( viewport() );
    //    resizeButton->setPixmap( SmallIcon("crop") );
    //    setCornerWidget( resizeButton );
    //    resizeButton->setEnabled( false );
    // connect(...);
    setAttribute(Qt::WA_InputMethodEnabled, true);

    // Grab pinch gestures to zoom and rotate the view
    grabGesture(Qt::PinchGesture);

    d->magnifierView = new MagnifierView(document, this);
    d->magnifierView->hide();
    d->magnifierView->setGeometry(0, 0, 351, 201); // TODO: more dynamic?

    connect(document, &Okular::Document::processMovieAction, this, &PageView::slotProcessMovieAction);
    connect(document, &Okular::Document::processRenditionAction, this, &PageView::slotProcessRenditionAction);

    // schedule the welcome message
    QMetaObject::invokeMethod(this, "slotShowWelcome", Qt::QueuedConnection);
}

PageView::~PageView()
{
#if HAVE_SPEECH
    if (d->m_tts) {
        d->m_tts->stopAllSpeechs();
    }
#endif

    if (d->pdfEditInspectionProcess) {
        d->pdfEditInspectionProcess->disconnect(this);
        d->pdfEditInspectionProcess->kill();
        d->pdfEditInspectionProcess->deleteLater();
        d->pdfEditInspectionProcess = nullptr;
    }

    delete d->mouseAnnotation;

    // delete the local storage structure

    // We need to assign it to a different list otherwise slotAnnotationWindowDestroyed
    // will bite us and clear d->m_annowindows
    QSet<AnnotWindow *> annowindows = d->m_annowindows;
    d->m_annowindows.clear();
    qDeleteAll(annowindows);

    // delete all widgets
    qDeleteAll(d->items);
    delete d->formsWidgetController;
    d->document->removeObserver(this);
    delete d;
}

void PageView::setupViewport(QWidget *viewport)
{
    notifyAnnotationWindowsAboutViewportBoundsChange();
    QAbstractScrollArea::setupViewport(viewport);
}

void PageView::setupBaseActions(KActionCollection *ac)
{
    d->actionCollection = ac;

    // Zoom actions ( higher scales takes lots of memory! )
    d->aZoom = new KSelectAction(QIcon::fromTheme(QStringLiteral("page-zoom")), i18n("Zoom"), this);
    d->aZoom->setIconText(i18nc("@action:button compact toolbar label", "Zoom"));
    ac->addAction(QStringLiteral("zoom_to"), d->aZoom);
    d->aZoom->setEditable(true);
    d->aZoom->setMaxComboViewCount(kZoomValues.size() + 3);
    connect(d->aZoom, &KSelectAction::actionTriggered, this, &PageView::slotZoom);
    updateZoomText();

    d->aZoomIn = KStandardAction::zoomIn(this, SLOT(slotZoomIn()), ac);

    d->aZoomOut = KStandardAction::zoomOut(this, SLOT(slotZoomOut()), ac);

    d->aZoomActual = KStandardAction::actualSize(this, &PageView::slotZoomActual, ac);
    d->aZoomActual->setText(i18n("Zoom to 100%"));
}

void PageView::setupViewerActions(KActionCollection *ac)
{
    d->actionCollection = ac;

    ac->setDefaultShortcut(d->aZoomIn, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Plus));
    ac->setDefaultShortcut(d->aZoomOut, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Minus));

    // orientation menu actions
    d->aRotateClockwise = new QAction(QIcon::fromTheme(QStringLiteral("object-rotate-right")), i18n("Rotate &Right"), this);
    d->aRotateClockwise->setIconText(i18nc("Rotate right", "Right"));
    ac->addAction(QStringLiteral("view_orientation_rotate_cw"), d->aRotateClockwise);
    d->aRotateClockwise->setEnabled(false);
    connect(d->aRotateClockwise, &QAction::triggered, this, &PageView::slotRotateClockwise);
    d->aRotateCounterClockwise = new QAction(QIcon::fromTheme(QStringLiteral("object-rotate-left")), i18n("Rotate &Left"), this);
    d->aRotateCounterClockwise->setIconText(i18nc("Rotate left", "Left"));
    ac->addAction(QStringLiteral("view_orientation_rotate_ccw"), d->aRotateCounterClockwise);
    d->aRotateCounterClockwise->setEnabled(false);
    connect(d->aRotateCounterClockwise, &QAction::triggered, this, &PageView::slotRotateCounterClockwise);
    d->aRotateOriginal = new QAction(i18n("Original Orientation"), this);
    ac->addAction(QStringLiteral("view_orientation_original"), d->aRotateOriginal);
    d->aRotateOriginal->setEnabled(false);
    connect(d->aRotateOriginal, &QAction::triggered, this, &PageView::slotRotateOriginal);

    // Trim View actions
    d->aTrimMode = new KActionMenu(i18n("&Trim View"), this);
    d->aTrimMode->setPopupMode(QToolButton::InstantPopup);
    ac->addAction(QStringLiteral("view_trim_mode"), d->aTrimMode);

    d->aTrimMargins = new KToggleAction(QIcon::fromTheme(QStringLiteral("trim-margins")), i18n("&Trim Margins"), d->aTrimMode->menu());
    d->aTrimMode->addAction(d->aTrimMargins);
    ac->addAction(QStringLiteral("view_trim_margins"), d->aTrimMargins);
    d->aTrimMargins->setData(QVariant::fromValue((int)Okular::Settings::EnumTrimMode::Margins));
    connect(d->aTrimMargins, &QAction::toggled, this, &PageView::slotTrimMarginsToggled);
    d->aTrimMargins->setChecked(Okular::Settings::trimMargins());

    d->aTrimToSelection = new KToggleAction(QIcon::fromTheme(QStringLiteral("trim-to-selection")), i18n("Trim To &Selection"), d->aTrimMode->menu());
    d->aTrimMode->addAction(d->aTrimToSelection);
    ac->addAction(QStringLiteral("view_trim_selection"), d->aTrimToSelection);
    d->aTrimToSelection->setData(QVariant::fromValue((int)Okular::Settings::EnumTrimMode::Selection));
    connect(d->aTrimToSelection, &QAction::toggled, this, &PageView::slotTrimToSelectionToggled);

    d->aZoomFitWidth = new KToggleAction(QIcon::fromTheme(QStringLiteral("zoom-fit-width")), i18n("Fit &Width"), this);
    ac->addAction(QStringLiteral("view_fit_to_width"), d->aZoomFitWidth);
    connect(d->aZoomFitWidth, &QAction::toggled, this, &PageView::slotFitToWidthToggled);

    d->aZoomFitPage = new KToggleAction(QIcon::fromTheme(QStringLiteral("zoom-fit-best")), i18n("Fit &Page"), this);
    ac->addAction(QStringLiteral("view_fit_to_page"), d->aZoomFitPage);
    connect(d->aZoomFitPage, &QAction::toggled, this, &PageView::slotFitToPageToggled);

    d->aZoomAutoFit = new KToggleAction(QIcon::fromTheme(QStringLiteral("zoom-fit-best")), i18n("&Auto Fit"), this);
    ac->addAction(QStringLiteral("view_auto_fit"), d->aZoomAutoFit);
    connect(d->aZoomAutoFit, &QAction::toggled, this, &PageView::slotAutoFitToggled);

    d->aFitWindowToPage = new QAction(QIcon::fromTheme(QStringLiteral("zoom-fit-width")), i18n("Fit Wi&ndow to Page"), this);
    d->aFitWindowToPage->setEnabled(Okular::Settings::viewMode() == (int)Okular::Settings::EnumViewMode::Single);
    ac->setDefaultShortcut(d->aFitWindowToPage, QKeySequence(Qt::CTRL | Qt::Key_J));
    ac->addAction(QStringLiteral("fit_window_to_page"), d->aFitWindowToPage);
    connect(d->aFitWindowToPage, &QAction::triggered, this, &PageView::slotFitWindowToPage);

    // View Mode action menu (Single Page, Facing Pages,...(choose), and Continuous (on/off))
    d->aViewModeMenu = new KActionMenu(QIcon::fromTheme(QStringLiteral("view-split-left-right")), i18n("&View Mode"), this);
    d->aViewModeMenu->setIconText(i18nc("@action:button compact toolbar label", "Exibição"));
    d->aViewModeMenu->setPopupMode(QToolButton::InstantPopup);
    ac->addAction(QStringLiteral("view_render_mode"), d->aViewModeMenu);

    d->viewModeActionGroup = new QActionGroup(this);
    auto addViewMode = [=, this](QAction *a, const QString &name, Okular::Settings::EnumViewMode::type id) {
        a->setCheckable(true);
        a->setData(int(id));
        d->aViewModeMenu->addAction(a);
        ac->addAction(name, a);
        d->viewModeActionGroup->addAction(a);
    };
    addViewMode(new QAction(QIcon::fromTheme(QStringLiteral("view-pages-single")), i18nc("@item:inmenu", "&Single Page"), this), QStringLiteral("view_render_mode_single"), Okular::Settings::EnumViewMode::Single);
    addViewMode(new QAction(QIcon::fromTheme(QStringLiteral("view-pages-facing")), i18nc("@item:inmenu", "&Facing Pages"), this), QStringLiteral("view_render_mode_facing"), Okular::Settings::EnumViewMode::Facing);
    addViewMode(new QAction(QIcon::fromTheme(QStringLiteral("view-pages-facing-first-centered")), i18nc("@item:inmenu", "Facing Pages (&Center First Page)"), this),
                QStringLiteral("view_render_mode_facing_center_first"),
                Okular::Settings::EnumViewMode::FacingFirstCentered);
    addViewMode(new QAction(QIcon::fromTheme(QStringLiteral("view-pages-overview")), i18nc("@item:inmenu", "&Overview"), this), QStringLiteral("view_render_mode_overview"), Okular::Settings::EnumViewMode::Summary);
    const QList<QAction *> viewModeActions = d->viewModeActionGroup->actions();
    for (QAction *viewModeAction : viewModeActions) {
        if (viewModeAction->data().toInt() == Okular::Settings::viewMode()) {
            viewModeAction->setChecked(true);
            break;
        }
    }
    connect(d->viewModeActionGroup, &QActionGroup::triggered, this, &PageView::slotViewMode);

    // Continuous view action, add to view mode action menu.
    d->aViewModeMenu->addSeparator();
    d->aViewContinuous = new KToggleAction(QIcon::fromTheme(QStringLiteral("view-pages-continuous")), i18n("&Continuous"), this);
    d->aViewModeMenu->addAction(d->aViewContinuous);
    ac->addAction(QStringLiteral("view_continuous"), d->aViewContinuous);
    connect(d->aViewContinuous, &QAction::toggled, this, &PageView::slotContinuousToggled);
    d->aViewContinuous->setChecked(Okular::Settings::viewContinuous());

    // Reading direction toggle action. (Checked means RTL, unchecked means LTR.)
    d->aReadingDirection = new KToggleAction(QIcon::fromTheme(QStringLiteral("format-text-direction-rtl")), i18nc("@action page layout", "Use Right to Left Reading Direction"), this);
    d->aReadingDirection->setChecked(Okular::Settings::rtlReadingDirection());
    ac->addAction(QStringLiteral("rtl_page_layout"), d->aReadingDirection);
    connect(d->aReadingDirection, &QAction::toggled, this, &PageView::slotReadingDirectionToggled);
    connect(Okular::SettingsCore::self(), &Okular::SettingsCore::configChanged, this, &PageView::slotUpdateReadingDirectionAction);

    // Mouse mode actions for viewer mode
    d->mouseModeActionGroup = new QActionGroup(this);
    d->mouseModeActionGroup->setExclusive(true);
    d->aMouseNormal = new QAction(QIcon::fromTheme(QStringLiteral("transform-browse")), i18n("&Browse"), this);
    d->aMouseNormal->setIconText(i18nc("@action:button compact toolbar label", "Navegar"));
    ac->addAction(QStringLiteral("mouse_drag"), d->aMouseNormal);
    connect(d->aMouseNormal, &QAction::triggered, this, &PageView::slotSetMouseNormal);
    d->aMouseNormal->setCheckable(true);
    ac->setDefaultShortcut(d->aMouseNormal, QKeySequence(Qt::CTRL | Qt::Key_1));
    d->aMouseNormal->setActionGroup(d->mouseModeActionGroup);
    d->aMouseNormal->setChecked(Okular::Settings::mouseMode() == Okular::Settings::EnumMouseMode::Browse);

    d->aMouseZoom = new QAction(QIcon::fromTheme(QStringLiteral("page-zoom")), i18n("&Zoom"), this);
    d->aMouseZoom->setIconText(i18nc("@action:button compact toolbar label", "Zoom"));
    ac->addAction(QStringLiteral("mouse_zoom"), d->aMouseZoom);
    connect(d->aMouseZoom, &QAction::triggered, this, &PageView::slotSetMouseZoom);
    d->aMouseZoom->setCheckable(true);
    ac->setDefaultShortcut(d->aMouseZoom, QKeySequence(Qt::CTRL | Qt::Key_2));
    d->aMouseZoom->setActionGroup(d->mouseModeActionGroup);
    d->aMouseZoom->setChecked(Okular::Settings::mouseMode() == Okular::Settings::EnumMouseMode::Zoom);

    d->aColorModeMenu = new ColorModeMenu(ac, this);
}

// WARNING: 'setupViewerActions' must have been called before this method
void PageView::setupActions(KActionCollection *ac)
{
    d->actionCollection = ac;

    ac->setDefaultShortcuts(d->aZoomIn, KStandardShortcut::zoomIn());
    ac->setDefaultShortcuts(d->aZoomOut, KStandardShortcut::zoomOut());

    // Mouse-Mode actions
    d->aMouseSelect = new QAction(QIcon::fromTheme(QStringLiteral("select-rectangular")), i18n("Area &Selection"), this);
    d->aMouseSelect->setIconText(i18nc("@action:button compact toolbar label", "Área"));
    ac->addAction(QStringLiteral("mouse_select"), d->aMouseSelect);
    connect(d->aMouseSelect, &QAction::triggered, this, &PageView::slotSetMouseSelect);
    d->aMouseSelect->setCheckable(true);
    ac->setDefaultShortcut(d->aMouseSelect, Qt::CTRL | Qt::Key_3);
    d->aMouseSelect->setActionGroup(d->mouseModeActionGroup);

    d->aMouseTextSelect = new QAction(QIcon::fromTheme(QStringLiteral("edit-select-text")), i18n("&Text Selection"), this);
    d->aMouseTextSelect->setIconText(i18nc("@action:button compact toolbar label", "Texto"));
    ac->addAction(QStringLiteral("mouse_textselect"), d->aMouseTextSelect);
    connect(d->aMouseTextSelect, &QAction::triggered, this, &PageView::slotSetMouseTextSelect);
    d->aMouseTextSelect->setCheckable(true);
    ac->setDefaultShortcut(d->aMouseTextSelect, Qt::CTRL | Qt::Key_4);
    d->aMouseTextSelect->setActionGroup(d->mouseModeActionGroup);

    d->aMouseTableSelect = new QAction(QIcon::fromTheme(QStringLiteral("table")), i18n("T&able Selection"), this);
    d->aMouseTableSelect->setIconText(i18nc("@action:button compact toolbar label", "Tabela"));
    ac->addAction(QStringLiteral("mouse_tableselect"), d->aMouseTableSelect);
    connect(d->aMouseTableSelect, &QAction::triggered, this, &PageView::slotSetMouseTableSelect);
    d->aMouseTableSelect->setCheckable(true);
    ac->setDefaultShortcut(d->aMouseTableSelect, Qt::CTRL | Qt::Key_5);
    d->aMouseTableSelect->setActionGroup(d->mouseModeActionGroup);

    d->aMouseMagnifier = new QAction(QIcon::fromTheme(QStringLiteral("document-preview")), i18n("&Magnifier"), this);
    d->aMouseMagnifier->setIconText(i18nc("@action:button compact toolbar label", "Lupa"));
    ac->addAction(QStringLiteral("mouse_magnifier"), d->aMouseMagnifier);
    connect(d->aMouseMagnifier, &QAction::triggered, this, &PageView::slotSetMouseMagnifier);
    d->aMouseMagnifier->setCheckable(true);
    ac->setDefaultShortcut(d->aMouseMagnifier, Qt::CTRL | Qt::Key_6);
    d->aMouseMagnifier->setActionGroup(d->mouseModeActionGroup);
    d->aMouseMagnifier->setChecked(Okular::Settings::mouseMode() == Okular::Settings::EnumMouseMode::Magnifier);

    // Mouse mode selection tools menu
    d->aMouseModeMenu = new ToggleActionMenu(i18nc("@action", "Selection Tools"), this);
    d->aMouseModeMenu->setIconText(i18nc("@action:button compact toolbar label", "Seleção"));
    d->aMouseModeMenu->setPopupMode(QToolButton::InstantPopup);
    d->aMouseModeMenu->addAction(d->aMouseSelect);
    d->aMouseModeMenu->addAction(d->aMouseTextSelect);
    d->aMouseModeMenu->addAction(d->aMouseTableSelect);
    connect(d->aMouseModeMenu->menu(), &QMenu::triggered, d->aMouseModeMenu, &ToggleActionMenu::setDefaultAction);
    ac->addAction(QStringLiteral("mouse_selecttools"), d->aMouseModeMenu);

    switch (Okular::Settings::mouseMode()) {
    case Okular::Settings::EnumMouseMode::TextSelect:
        d->aMouseTextSelect->setChecked(true);
        d->aMouseModeMenu->setDefaultAction(d->aMouseTextSelect);
        break;
    case Okular::Settings::EnumMouseMode::RectSelect:
        d->aMouseSelect->setChecked(true);
        d->aMouseModeMenu->setDefaultAction(d->aMouseSelect);
        break;
    case Okular::Settings::EnumMouseMode::TableSelect:
        d->aMouseTableSelect->setChecked(true);
        d->aMouseModeMenu->setDefaultAction(d->aMouseTableSelect);
        break;
    default:
        d->aMouseModeMenu->setDefaultAction(d->aMouseTextSelect);
    }

    // Create signature action
    d->aSignature = new QAction(QIcon::fromTheme(QStringLiteral("document-edit-sign")), i18n("Digitally &Sign…"), this);
    ac->addAction(QStringLiteral("add_digital_signature"), d->aSignature);
    connect(d->aSignature, &QAction::triggered, this, &PageView::slotSignature);

    setupNativeBookmarkActions(ac);
    setupPageOrganizerActions(ac);
    setupPdfEditActions(ac);
    setupAiChatActions(ac);

    // speak actions
#if HAVE_SPEECH
    d->aSpeakDoc = new QAction(QIcon::fromTheme(QStringLiteral("text-speak")), i18n("Speak Whole Document"), this);
    ac->addAction(QStringLiteral("speak_document"), d->aSpeakDoc);
    d->aSpeakDoc->setEnabled(false);
    connect(d->aSpeakDoc, &QAction::triggered, this, &PageView::slotSpeakDocument);

    d->aSpeakDocFromPage = new QAction(QIcon::fromTheme(QStringLiteral("text-speak")), i18n("Speak From Current Page"), this);
    ac->addAction(QStringLiteral("speak_from_current_page"), d->aSpeakDocFromPage);
    d->aSpeakDocFromPage->setEnabled(false);
    connect(d->aSpeakDocFromPage, &QAction::triggered, this, &PageView::slotSpeakFromCurrentPage);

    d->aSpeakPage = new QAction(QIcon::fromTheme(QStringLiteral("text-speak")), i18n("Speak Current Page"), this);
    ac->addAction(QStringLiteral("speak_current_page"), d->aSpeakPage);
    d->aSpeakPage->setEnabled(false);
    connect(d->aSpeakPage, &QAction::triggered, this, &PageView::slotSpeakCurrentPage);

    d->aSpeakStop = new QAction(QIcon::fromTheme(QStringLiteral("media-playback-stop")), i18n("Stop Speaking"), this);
    ac->addAction(QStringLiteral("speak_stop_all"), d->aSpeakStop);
    d->aSpeakStop->setEnabled(false);
    connect(d->aSpeakStop, &QAction::triggered, this, &PageView::slotStopSpeaks);

    d->aSpeakPauseResume = new QAction(QIcon::fromTheme(QStringLiteral("media-playback-pause")), i18n("Pause/Resume Speaking"), this);
    ac->addAction(QStringLiteral("speak_pause_resume"), d->aSpeakPauseResume);
    d->aSpeakPauseResume->setEnabled(false);
    connect(d->aSpeakPauseResume, &QAction::triggered, this, &PageView::slotPauseResumeSpeech);
#else
    d->aSpeakDoc = nullptr;
    d->aSpeakPage = nullptr;
    d->aSpeakStop = nullptr;
    d->aSpeakPauseResume = nullptr;
#endif

    // Other actions
    QAction *su = new QAction(i18n("Scroll Up"), this);
    ac->addAction(QStringLiteral("view_scroll_up"), su);
    connect(su, &QAction::triggered, this, &PageView::slotAutoScrollUp);
    ac->setDefaultShortcut(su, QKeySequence(Qt::SHIFT | Qt::Key_Up));
    addAction(su);

    QAction *sd = new QAction(i18n("Scroll Down"), this);
    ac->addAction(QStringLiteral("view_scroll_down"), sd);
    connect(sd, &QAction::triggered, this, &PageView::slotAutoScrollDown);
    ac->setDefaultShortcut(sd, QKeySequence(Qt::SHIFT | Qt::Key_Down));
    addAction(sd);

    QAction *spu = new QAction(i18n("Scroll Page Up"), this);
    ac->addAction(QStringLiteral("view_scroll_page_up"), spu);
    connect(spu, &QAction::triggered, this, &PageView::slotScrollUp);
    ac->setDefaultShortcut(spu, QKeySequence(Qt::SHIFT | Qt::Key_Space));
    addAction(spu);

    QAction *spd = new QAction(i18n("Scroll Page Down"), this);
    ac->addAction(QStringLiteral("view_scroll_page_down"), spd);
    connect(spd, &QAction::triggered, this, &PageView::slotScrollDown);
    ac->setDefaultShortcut(spd, QKeySequence(Qt::Key_Space));
    addAction(spd);

    d->aToggleForms = new KToggleAction(i18n("Show Forms"), this);
    ac->addAction(QStringLiteral("view_toggle_forms"), d->aToggleForms);
    connect(d->aToggleForms, &QAction::toggled, this, &PageView::slotToggleForms);
    d->aToggleForms->setEnabled(false);
    toggleFormWidgets(false);

    // Setup undo and redo actions
    QAction *kundo = KStandardAction::create(KStandardAction::Undo, d->document, SLOT(undo()), ac);
    QAction *kredo = KStandardAction::create(KStandardAction::Redo, d->document, SLOT(redo()), ac);
    connect(d->document, &Okular::Document::canUndoChanged, kundo, &QAction::setEnabled);
    connect(d->document, &Okular::Document::canRedoChanged, kredo, &QAction::setEnabled);
    kundo->setEnabled(false);
    kredo->setEnabled(false);

    d->annotator = new PageViewAnnotator(this, d->document);
    connect(d->annotator, &PageViewAnnotator::toolActive, this, [&](bool selected) {
        if (selected) {
            QAction *aMouseMode = d->mouseModeActionGroup->checkedAction();
            if (aMouseMode) {
                aMouseMode->setChecked(false);
            }
        } else {
            switch (d->mouseMode) {
            case Okular::Settings::EnumMouseMode::Browse:
                d->aMouseNormal->setChecked(true);
                break;
            case Okular::Settings::EnumMouseMode::Zoom:
                d->aMouseZoom->setChecked(true);
                break;
            case Okular::Settings::EnumMouseMode::RectSelect:
                d->aMouseSelect->setChecked(true);
                break;
            case Okular::Settings::EnumMouseMode::TableSelect:
                d->aMouseTableSelect->setChecked(true);
                break;
            case Okular::Settings::EnumMouseMode::Magnifier:
                d->aMouseMagnifier->setChecked(true);
                break;
            case Okular::Settings::EnumMouseMode::TextSelect:
                d->aMouseTextSelect->setChecked(true);
                break;
            }
        }
    });
    connect(d->annotator, &PageViewAnnotator::toolActive, d->mouseAnnotation, &MouseAnnotation::reset);
    connect(d->annotator, &PageViewAnnotator::requestOpenNewlySignedFile, this, &PageView::requestOpenNewlySignedFile);
    d->annotator->setupActions(ac);
}

bool PageView::canFitPageWidth() const
{
    return Okular::Settings::viewMode() != Okular::Settings::EnumViewMode::Single || d->zoomMode != ZoomFitWidth;
}

void PageView::fitPageWidth(int page)
{
    // zoom: Fit Width, columns: 1. setActions + relayout + setPage + update
    d->zoomMode = ZoomFitWidth;
    Okular::Settings::setViewMode(Okular::Settings::EnumViewMode::Single);
    d->aZoomFitWidth->setChecked(true);
    d->aZoomFitPage->setChecked(false);
    d->aZoomAutoFit->setChecked(false);
    updateViewMode(Okular::Settings::EnumViewMode::Single);
    viewport()->setUpdatesEnabled(false);
    slotRelayoutPages();
    viewport()->setUpdatesEnabled(true);
    d->document->setViewportPage(page);
    updateZoomText();
    setFocus();
}

void PageView::openAnnotationWindow(Okular::Annotation *annotation, int pageNumber)
{
    if (!annotation) {
        return;
    }

    // find the annot window
    AnnotWindow *existWindow = nullptr;
    for (AnnotWindow *aw : std::as_const(d->m_annowindows)) {
        if (aw->annotation() == annotation) {
            existWindow = aw;
            break;
        }
    }

    if (existWindow == nullptr) {
        const auto initialViewportBounds = viewportBoundsForAnnotationWindows();
        existWindow = new AnnotWindow(this, initialViewportBounds, annotation, d->document, pageNumber);
        connect(existWindow, &QObject::destroyed, this, &PageView::slotAnnotationWindowDestroyed);

        d->m_annowindows << existWindow;
    } else {
        existWindow->raise();
        existWindow->findChild<KTextEdit *>()->setFocus();
    }

    existWindow->show();
}

void PageView::slotAnnotationWindowDestroyed(QObject *window)
{
    d->m_annowindows.remove(static_cast<AnnotWindow *>(window));
}

void PageView::displayMessage(const QString &message, const QString &details, PageViewMessage::Icon icon, int duration)
{
    // Errors carrying details (e.g. helper rejection reasons) are too important to
    // truncate in the transient OSD overlay, which only renders one or two lines.
    // Route them to a modal dialog regardless of the showOSD preference so the user
    // can read the full diagnostic via the "Show Details" disclosure.
    const bool errorNeedsModal = (icon == PageViewMessage::Error && !details.isEmpty());
    if (!Okular::Settings::showOSD() || errorNeedsModal) {
        if (icon == PageViewMessage::Error) {
            if (!details.isEmpty()) {
                KMessageBox::detailedError(this, message, details);
            } else {
                KMessageBox::error(this, message);
            }
        }
        return;
    }

    // hide messageWindow if string is empty
    if (message.isEmpty()) {
        d->messageWindow->hide();
        return;
    }

    // display message (duration is length dependent)
    if (duration == -1) {
        duration = 500 + 100 * message.length();
        if (!details.isEmpty()) {
            duration += 500 + 100 * details.length();
        }
    }
    d->messageWindow->display(message, details, icon, duration);
}

void PageView::reparseConfig()
{
    // set smooth scrolling policies
    PageView::updateSmoothScrollAnimationSpeed();

    // set the scroll bars policies
    Qt::ScrollBarPolicy scrollBarMode = Okular::Settings::showScrollBars() ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff;
    if (horizontalScrollBarPolicy() != scrollBarMode) {
        setHorizontalScrollBarPolicy(scrollBarMode);
        setVerticalScrollBarPolicy(scrollBarMode);
    }

    if (Okular::Settings::viewMode() == Okular::Settings::EnumViewMode::Summary && ((int)Okular::Settings::viewColumns() != d->setting_viewCols)) {
        d->setting_viewCols = Okular::Settings::viewColumns();

        slotRelayoutPages();
    }

    if (Okular::Settings::rtlReadingDirection() != d->rtl_Mode) {
        d->rtl_Mode = Okular::Settings::rtlReadingDirection();
        slotRelayoutPages();
    }

    updatePageStep();

    if (d->annotator) {
        d->annotator->reparseConfig();
    }

    // Something like invert colors may have changed
    // As we don't have a way to find out the old value
    // We just update the viewport, this shouldn't be that bad
    // since it's just a repaint of pixmaps we already have
    viewport()->update();
}

KActionCollection *PageView::actionCollection() const
{
    return d->actionCollection;
}

QAction *PageView::toggleFormsAction() const
{
    return d->aToggleForms;
}

int PageView::contentAreaWidth() const
{
    return horizontalScrollBar()->maximum() + viewport()->width();
}

int PageView::contentAreaHeight() const
{
    return verticalScrollBar()->maximum() + viewport()->height();
}

QPoint PageView::contentAreaPosition() const
{
    return QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
}

QPoint PageView::contentAreaPoint(const QPoint pos) const
{
    return pos + contentAreaPosition();
}

QPointF PageView::contentAreaPoint(const QPointF pos) const
{
    return pos + contentAreaPosition();
}

QString PageViewPrivate::selectedText() const
{
    if (pagesWithTextSelection.isEmpty()) {
        return QString();
    }

    QString text;
    QList<int> selpages = pagesWithTextSelection.values();
    std::sort(selpages.begin(), selpages.end());
    const Okular::Page *pg = nullptr;
    if (selpages.count() == 1) {
        pg = document->page(selpages.first());
        text.append(pg->text(pg->textSelection(), Okular::TextPage::CentralPixelTextAreaInclusionBehaviour));
    } else {
        pg = document->page(selpages.first());
        text.append(pg->text(pg->textSelection(), Okular::TextPage::CentralPixelTextAreaInclusionBehaviour));
        int end = selpages.count() - 1;
        for (int i = 1; i < end; ++i) {
            pg = document->page(selpages.at(i));
            text.append(pg->text(nullptr, Okular::TextPage::CentralPixelTextAreaInclusionBehaviour));
        }
        pg = document->page(selpages.last());
        text.append(pg->text(pg->textSelection(), Okular::TextPage::CentralPixelTextAreaInclusionBehaviour));
    }

    if (text.endsWith(QLatin1Char('\n'))) {
        text.chop(1);
    }
    return text;
}

QMimeData *PageView::getTableContents() const
{
    QString selText;
    QString selHtml;
    QList<double> xs = d->tableSelectionCols;
    QList<double> ys = d->tableSelectionRows;
    xs.prepend(0.0);
    xs.append(1.0);
    ys.prepend(0.0);
    ys.append(1.0);
    selHtml = QString::fromLatin1(
        "<html><head>"
        "<meta content=\"text/html; charset=utf-8\" http-equiv=\"Content-Type\">"
        "</head><body><table>");
    for (int r = 0; r + 1 < ys.length(); r++) {
        selHtml += QLatin1String("<tr>");
        for (int c = 0; c + 1 < xs.length(); c++) {
            Okular::NormalizedRect cell(xs[c], ys[r], xs[c + 1], ys[r + 1]);
            if (c) {
                selText += QLatin1Char('\t');
            }
            QString txt;
            for (const TableSelectionPart &tsp : std::as_const(d->tableSelectionParts)) {
                // first, crop the cell to this part
                if (!tsp.rectInSelection.intersects(cell)) {
                    continue;
                }
                Okular::NormalizedRect cellPart = tsp.rectInSelection & cell; // intersection

                // second, convert it from table coordinates to part coordinates
                cellPart.left -= tsp.rectInSelection.left;
                cellPart.left /= (tsp.rectInSelection.right - tsp.rectInSelection.left);
                cellPart.right -= tsp.rectInSelection.left;
                cellPart.right /= (tsp.rectInSelection.right - tsp.rectInSelection.left);
                cellPart.top -= tsp.rectInSelection.top;
                cellPart.top /= (tsp.rectInSelection.bottom - tsp.rectInSelection.top);
                cellPart.bottom -= tsp.rectInSelection.top;
                cellPart.bottom /= (tsp.rectInSelection.bottom - tsp.rectInSelection.top);

                // third, convert from part coordinates to item coordinates
                cellPart.left *= (tsp.rectInItem.right - tsp.rectInItem.left);
                cellPart.left += tsp.rectInItem.left;
                cellPart.right *= (tsp.rectInItem.right - tsp.rectInItem.left);
                cellPart.right += tsp.rectInItem.left;
                cellPart.top *= (tsp.rectInItem.bottom - tsp.rectInItem.top);
                cellPart.top += tsp.rectInItem.top;
                cellPart.bottom *= (tsp.rectInItem.bottom - tsp.rectInItem.top);
                cellPart.bottom += tsp.rectInItem.top;

                // now get the text
                Okular::RegularAreaRect rects;
                rects.append(cellPart);
                txt += tsp.item->page()->text(&rects, Okular::TextPage::CentralPixelTextAreaInclusionBehaviour);
            }
            QString html = txt;
            selText += txt.replace(QLatin1Char('\n'), QLatin1Char(' '));
            html.replace(QLatin1Char('&'), QLatin1String("&amp;")).replace(QLatin1Char('<'), QLatin1String("&lt;")).replace(QLatin1Char('>'), QLatin1String("&gt;"));
            // Remove newlines, do not turn them into <br>, because
            // Excel interprets <br> within cell as new cell...
            html.replace(QLatin1Char('\n'), QLatin1String(" "));
            selHtml += QStringLiteral("<td>") + html + QStringLiteral("</td>");
        }
        selText += QLatin1Char('\n');
        selHtml += QLatin1String("</tr>\n");
    }
    selHtml += QLatin1String("</table></body></html>\n");

    QMimeData *md = new QMimeData();
    md->setText(selText);
    md->setHtml(selHtml);

    return md;
}

void PageView::copyTextSelection(TextCopyMode mode) const
{
    switch (d->mouseMode) {
    case Okular::Settings::EnumMouseMode::Browse: {
        if (auto *annotation = d->mouseAnnotation->annotation()) {
            const QString text = annotation->contents();
            if (!text.isEmpty()) {
                QClipboard *cb = QApplication::clipboard();
                cb->setText(text, QClipboard::Clipboard);
            }
        }
    } break;

    case Okular::Settings::EnumMouseMode::TableSelect: {
        QClipboard *cb = QApplication::clipboard();
        cb->setMimeData(getTableContents(), QClipboard::Clipboard);
    } break;

    case Okular::Settings::EnumMouseMode::TextSelect: {
        QString text = d->selectedText();
        if (!text.isEmpty()) {
            QClipboard *cb = QApplication::clipboard();
            if (mode == TextCopyMode::WithoutLineBreaks) {
                // copy the text without line breaks
                cb->setText(Okular::removeLineBreaks(text), QClipboard::Clipboard);
            } else {
                // Copy the original text without any modifications
                cb->setText(text, QClipboard::Clipboard);
            }
        }
    } break;
    }
}

void PageView::selectAll()
{
    for (const PageViewItem *item : std::as_const(d->items)) {
        std::unique_ptr<Okular::RegularAreaRect> area = textSelectionForItem(item);
        d->pagesWithTextSelection.insert(item->pageNumber());
        d->document->setPageTextSelection(item->pageNumber(), std::move(area), palette().color(QPalette::Active, QPalette::Highlight));
    }
}

void PageView::createAnnotationsVideoWidgets(PageViewItem *item, const QList<Okular::Annotation *> &annotations)
{
    qDeleteAll(item->videoWidgets());
    item->videoWidgets().clear();

    for (Okular::Annotation *a : annotations) {
        if (a->subType() == Okular::Annotation::AMovie) {
            Okular::MovieAnnotation *movieAnn = static_cast<Okular::MovieAnnotation *>(a);
            VideoWidget *vw = new VideoWidget(movieAnn, movieAnn->movie(), d->document, viewport());
            item->videoWidgets().insert(movieAnn->movie(), vw);
            vw->pageInitialized();
        } else if (a->subType() == Okular::Annotation::ARichMedia) {
            Okular::RichMediaAnnotation *richMediaAnn = static_cast<Okular::RichMediaAnnotation *>(a);
            VideoWidget *vw = new VideoWidget(richMediaAnn, richMediaAnn->movie(), d->document, viewport());
            item->videoWidgets().insert(richMediaAnn->movie(), vw);
            vw->pageInitialized();
        } else if (a->subType() == Okular::Annotation::AScreen) {
            const Okular::ScreenAnnotation *screenAnn = static_cast<Okular::ScreenAnnotation *>(a);
            Okular::Movie *movie = GuiUtils::renditionMovieFromScreenAnnotation(screenAnn);
            if (movie) {
                VideoWidget *vw = new VideoWidget(screenAnn, movie, d->document, viewport());
                item->videoWidgets().insert(movie, vw);
                vw->pageInitialized();
            }
        }
    }
}

// BEGIN DocumentObserver inherited methods
void PageView::notifySetup(const QList<Okular::Page *> &pageSet, int setupFlags)
{
    bool documentChanged = setupFlags & Okular::DocumentObserver::DocumentChanged;
    const bool allowfillforms = d->document->isAllowed(Okular::AllowFillForms);

    // reuse current pages if nothing new
    if ((pageSet.count() == d->items.count()) && !documentChanged && !(setupFlags & Okular::DocumentObserver::NewLayoutForPages)) {
        int count = pageSet.count();
        for (int i = 0; (i < count) && !documentChanged; i++) {
            if ((int)pageSet[i]->number() != d->items[i]->pageNumber()) {
                documentChanged = true;
            } else {
                // even if the document has not changed, allowfillforms may have
                // changed, so update all fields' "canBeFilled" flag
                const QSet<FormWidgetIface *> formWidgetsList = d->items[i]->formWidgets();
                for (FormWidgetIface *w : formWidgetsList) {
                    w->setCanBeFilled(allowfillforms);
                }
            }
        }

        if (!documentChanged) {
            if (setupFlags & Okular::DocumentObserver::UrlChanged) {
                // Here with UrlChanged and no document changed it means we
                // need to update all the Annotation* and Form* otherwise
                // they still point to the old document ones, luckily the old ones are still
                // around so we can look for the new ones using unique ids, etc
                d->mouseAnnotation->updateAnnotationPointers();

                for (AnnotWindow *aw : std::as_const(d->m_annowindows)) {
                    Okular::Annotation *newA = d->document->page(aw->pageNumber())->annotation(aw->annotation()->uniqueName());
                    aw->updateAnnotation(newA);
                }

                const QRect viewportRect(horizontalScrollBar()->value(), verticalScrollBar()->value(), viewport()->width(), viewport()->height());
                for (int i = 0; i < count; i++) {
                    PageViewItem *item = d->items[i];
                    const QSet<FormWidgetIface *> fws = item->formWidgets();
                    for (FormWidgetIface *w : fws) {
                        Okular::FormField *f = Okular::PagePrivate::findEquivalentForm(d->document->page(i), w->formField());
                        if (f) {
                            w->setFormField(f);
                        } else {
                            qWarning() << "Lost form field on document save, something is wrong";
                            item->formWidgets().remove(w);
                            delete w;
                        }
                    }

                    // For the video widgets we don't really care about reusing them since they don't contain much info so just
                    // create them again
                    createAnnotationsVideoWidgets(item, pageSet[i]->annotations());
                    const QHash<const Okular::Movie *, VideoWidget *> videoWidgets = item->videoWidgets();
                    for (VideoWidget *vw : videoWidgets) {
                        const Okular::NormalizedRect r = vw->normGeometry();
                        vw->setGeometry(qRound(item->uncroppedGeometry().left() + item->uncroppedWidth() * r.left) + 1 - viewportRect.left(),
                                        qRound(item->uncroppedGeometry().top() + item->uncroppedHeight() * r.top) + 1 - viewportRect.top(),
                                        qRound(fabs(r.right - r.left) * item->uncroppedGeometry().width()),
                                        qRound(fabs(r.bottom - r.top) * item->uncroppedGeometry().height()));

                        // Workaround, otherwise the size somehow gets lost
                        vw->show();
                        vw->hide();
                    }
                }
            }

            return;
        }
    }

    // mouseAnnotation must not access our PageViewItem widgets any longer
    d->mouseAnnotation->reset();
    if (documentChanged) {
        finishPdfEditInlineTextEdit(false);
        d->pdfEditModel.clear();
        d->pdfEditInspectedPages.clear();
        d->pdfEditInspectionFailedPages.clear();
        d->pdfEditInspectionQueuedPages.clear();
        d->pdfEditInspectionQueue.clear();
        if (d->pdfEditInspectionTimer) {
            d->pdfEditInspectionTimer->stop();
        }
        if (d->pdfEditInspectionProcess) {
            d->pdfEditInspectionProcess->kill();
            d->pdfEditInspectionProcess->deleteLater();
            d->pdfEditInspectionProcess = nullptr;
            d->pdfEditInspectionActivePage = 0;
            d->pdfEditInspectionActivePath.clear();
        }
        d->pdfEditInspectionWarningShown = false;
        d->pdfEditMode = false;
        d->pdfEditDragging = false;
        d->pdfEditSnapGuides.clear();
        if (d->pdfEditPendingPanel) {
            d->pdfEditPendingPanel->hide();
        }
        if (d->pdfEditDashboardAction) {
            d->pdfEditDashboardAction->setChecked(false);
        }
        setPdfEditToolBarVisible(false);
        updatePdfEditActions();
    }

    // delete all widgets (one for each page in pageSet)
    qDeleteAll(d->items);
    d->items.clear();
    d->visibleItems.clear();
    d->pagesWithTextSelection.clear();
    toggleFormWidgets(false);
    if (d->formsWidgetController) {
        d->formsWidgetController->dropRadioButtons();
    }

    bool haspages = !pageSet.isEmpty();
    bool hasformwidgets = false;
    // create children widgets
    for (const Okular::Page *page : pageSet) {
        PageViewItem *item = new PageViewItem(page);
        d->items.push_back(item);
#ifdef PAGEVIEW_DEBUG
        qCDebug(OkularUiDebug).nospace() << "cropped geom for " << d->items.last()->pageNumber() << " is " << d->items.last()->croppedGeometry();
#endif
        const QList<Okular::FormField *> pageFields = page->formFields();
        for (Okular::FormField *ff : pageFields) {
            FormWidgetIface *w = FormWidgetFactory::createWidget(ff, this);
            if (w) {
                w->setPageItem(item);
                w->setFormWidgetsController(d->formWidgetsController());
                w->setVisibility(false);
                w->setCanBeFilled(allowfillforms);
                item->formWidgets().insert(w);
                hasformwidgets = true;
            }
        }

        createAnnotationsVideoWidgets(item, page->annotations());
    }

    // invalidate layout so relayout/repaint will happen on next viewport change
    if (haspages) {
        // We do a delayed call to slotRelayoutPages but also set the dirtyLayout
        // because we might end up in notifyViewportChanged while slotRelayoutPages
        // has not been done and we don't want that to happen
        d->dirtyLayout = true;
        QMetaObject::invokeMethod(this, "slotRelayoutPages", Qt::QueuedConnection);
    } else {
        // update the mouse cursor when closing because we may have close through a link and
        // want the cursor to come back to the normal cursor
        updateCursor();
        // then, make the message window and scrollbars disappear, and trigger a repaint
        d->messageWindow->hide();
        resizeContentArea(QSize(0, 0));
        viewport()->update(); // when there is no change to the scrollbars, no repaint would
                              // be done and the old document would still be shown
    }

    // OSD (Message balloons) to display pages
    if (documentChanged && pageSet.count() > 0) {
        d->messageWindow->display(i18np(" Loaded a one-page document.", " Loaded a %1-page document.", pageSet.count()), QString(), PageViewMessage::Info, 4000);
    }

    updateActionState(haspages, hasformwidgets);

    // We need to assign it to a different list otherwise slotAnnotationWindowDestroyed
    // will bite us and clear d->m_annowindows
    QSet<AnnotWindow *> annowindows = d->m_annowindows;
    d->m_annowindows.clear();
    qDeleteAll(annowindows);

    selectionClear();
}

void PageView::updateActionState(bool haspages, bool hasformwidgets)
{
    if (d->aTrimMargins) {
        d->aTrimMargins->setEnabled(haspages);
    }

    if (d->aTrimToSelection) {
        d->aTrimToSelection->setEnabled(haspages);
    }

    if (d->aViewModeMenu) {
        d->aViewModeMenu->setEnabled(haspages);
    }

    if (d->aViewContinuous) {
        d->aViewContinuous->setEnabled(haspages);
    }

    updateZoomActionsEnabledStatus();

    if (d->aColorModeMenu) {
        d->aColorModeMenu->setEnabled(haspages);
    }

    if (d->aReadingDirection) {
        d->aReadingDirection->setEnabled(haspages);
    }

    if (d->mouseModeActionGroup) {
        d->mouseModeActionGroup->setEnabled(haspages);
    }
    if (d->aMouseModeMenu) {
        d->aMouseModeMenu->setEnabled(haspages);
    }

    if (d->aRotateClockwise) {
        d->aRotateClockwise->setEnabled(haspages);
    }
    if (d->aRotateCounterClockwise) {
        d->aRotateCounterClockwise->setEnabled(haspages);
    }
    if (d->aRotateOriginal) {
        d->aRotateOriginal->setEnabled(haspages);
    }
    if (d->aToggleForms) { // may be null if dummy mode is on
        d->aToggleForms->setEnabled(haspages && hasformwidgets);
    }
    bool allowAnnotations = d->document->isAllowed(Okular::AllowNotes);
    if (d->annotator) {
        bool allowTools = haspages && allowAnnotations;
        d->annotator->setToolsEnabled(allowTools);
        d->annotator->setTextToolsEnabled(allowTools && d->document->supportsSearching());
    }

    if (d->aSignature) {
        const bool canSign = d->document->canSign();
        d->aSignature->setEnabled(canSign && haspages);
    }

#if HAVE_SPEECH
    if (d->aSpeakDoc) {
        const bool enablettsactions = haspages ? Okular::Settings::useTTS() : false;
        d->aSpeakDoc->setEnabled(enablettsactions);
        d->aSpeakDocFromPage->setEnabled(enablettsactions);
        d->aSpeakPage->setEnabled(enablettsactions);
    }
#endif
    if (d->aMouseMagnifier) {
        d->aMouseMagnifier->setEnabled(d->document->supportsTiles());
    }
    if (d->aFitWindowToPage) {
        d->aFitWindowToPage->setEnabled(haspages && !getContinuousMode());
    }
    const bool canMutateLocalPdf = haspages && isLocalPdfUrl(d->document->currentDocument());
    if (d->nativeBookmarkAction) {
        d->nativeBookmarkAction->setEnabled(canMutateLocalPdf);
    }
    if (d->pageOrganizerDashboardAction) {
        d->pageOrganizerDashboardAction->setEnabled(haspages);
        d->pageOrganizerDashboardAction->setChecked(d->pageOrganizerMode);
    }
    if (d->pageOrganizerReturnAction) {
        d->pageOrganizerReturnAction->setEnabled(haspages && d->pageOrganizerMode);
    }
    if (d->pageOrganizerInsertMenu) {
        d->pageOrganizerInsertMenu->setEnabled(canMutateLocalPdf);
    }
    for (QAction *pageAction : std::as_const(d->pageOrganizerPdfActions)) {
        pageAction->setEnabled(canMutateLocalPdf);
    }
    for (QAction *placeholderAction : std::as_const(d->pageOrganizerPlaceholderActions)) {
        placeholderAction->setEnabled(haspages);
    }
    updatePageOrganizerSelectionActions();
    updatePdfEditActions();
    for (QAction *aiChatAction : std::as_const(d->aiChatActions)) {
        aiChatAction->setEnabled(haspages);
    }
}

void PageView::setupActionsPostGUIActivated()
{
    d->annotator->setupActionsPostGUIActivated();
    if (!d->pageOrganizerMode) {
        setPageOrganizerToolBarVisible(false);
    }
    if (!d->pdfEditMode) {
        setPdfEditToolBarVisible(false);
    }
}

bool PageView::areSourceLocationsShownGraphically() const
{
    return Okular::Settings::showSourceLocationsGraphically();
}

void PageView::setShowSourceLocationsGraphically(bool show)
{
    if (show == Okular::Settings::showSourceLocationsGraphically()) {
        return;
    }
    Okular::Settings::setShowSourceLocationsGraphically(show);
    viewport()->update();
}

void PageView::setLastSourceLocationViewport(const Okular::DocumentViewport &vp)
{
    if (vp.rePos.enabled) {
        d->lastSourceLocationViewportNormalizedX = normClamp(vp.rePos.normalizedX, 0.5);
        d->lastSourceLocationViewportNormalizedY = normClamp(vp.rePos.normalizedY, 0.0);
    } else {
        d->lastSourceLocationViewportNormalizedX = 0.5;
        d->lastSourceLocationViewportNormalizedY = 0.0;
    }
    d->lastSourceLocationViewportPageNumber = vp.pageNumber;
    viewport()->update();
}

void PageView::clearLastSourceLocationViewport()
{
    d->lastSourceLocationViewportPageNumber = -1;
    d->lastSourceLocationViewportNormalizedX = 0.0;
    d->lastSourceLocationViewportNormalizedY = 0.0;
    viewport()->update();
}

void PageView::notifyViewportChanged(bool smoothMove)
{
    QMetaObject::invokeMethod(this, "slotRealNotifyViewportChanged", Qt::QueuedConnection, Q_ARG(bool, smoothMove));
}

void PageView::slotRealNotifyViewportChanged(bool smoothMove)
{
    // if we are the one changing viewport, skip this notify
    if (d->blockViewport) {
        return;
    }

    // block setViewport outgoing calls
    d->blockViewport = true;

    // find PageViewItem matching the viewport description
    const Okular::DocumentViewport &vp = d->document->viewport();
    const PageViewItem *item = nullptr;
    for (const PageViewItem *tmpItem : std::as_const(d->items)) {
        if (tmpItem->pageNumber() == vp.pageNumber) {
            item = tmpItem;
            break;
        }
    }
    if (!item) {
        qCWarning(OkularUiDebug) << "viewport for page" << vp.pageNumber << "has no matching item!";
        d->blockViewport = false;
        return;
    }
#ifdef PAGEVIEW_DEBUG
    qCDebug(OkularUiDebug) << "document viewport changed";
#endif
    // relayout in "Single Pages" mode or if a relayout is pending
    d->blockPixmapsRequest = true;
    if (!getContinuousMode() || d->dirtyLayout) {
        slotRelayoutPages();
    }

    // restore viewport center or use default {x-center,v-top} alignment
    const QPoint centerCoord = viewportToContentArea(vp);

    // if smooth movement requested, setup parameters and start it
    center(centerCoord.x(), centerCoord.y(), smoothMove);

    d->blockPixmapsRequest = false;

    // request visible pixmaps in the current viewport and recompute it
    slotRequestVisiblePixmaps();

    // enable setViewport calls
    d->blockViewport = false;

    if (viewport()) {
        viewport()->update();
    }

    // since the page has moved below cursor, update it
    updateCursor();
}

void PageView::notifyPageChanged(int pageNumber, int changedFlags)
{
    // only handle pixmap / highlight changes notifies
    if (changedFlags & DocumentObserver::Bookmark) {
        return;
    }

    if (changedFlags & DocumentObserver::Annotations) {
        const QList<Okular::Annotation *> annots = d->document->page(pageNumber)->annotations();
        const QList<Okular::Annotation *>::ConstIterator annItEnd = annots.end();
        QSet<AnnotWindow *>::Iterator it = d->m_annowindows.begin();
        for (; it != d->m_annowindows.end();) {
            QList<Okular::Annotation *>::ConstIterator annIt = std::find(annots.begin(), annots.end(), (*it)->annotation());
            if (annIt != annItEnd) {
                (*it)->reloadInfo();
                ++it;
            } else {
                AnnotWindow *w = *it;
                it = d->m_annowindows.erase(it);
                // Need to delete after removing from the list
                // otherwise deleting will call slotAnnotationWindowDestroyed which will mess
                // the list and the iterators
                delete w;
            }
        }

        d->mouseAnnotation->notifyAnnotationChanged(pageNumber);
    }

    if (changedFlags & DocumentObserver::BoundingBox) {
#ifdef PAGEVIEW_DEBUG
        qCDebug(OkularUiDebug) << "BoundingBox change on page" << pageNumber;
#endif
        slotRelayoutPages();
        slotRequestVisiblePixmaps(); // TODO: slotRelayoutPages() may have done this already!
        // Repaint the whole widget since layout may have changed
        viewport()->update();
        return;
    }

    // iterate over visible items: if page(pageNumber) is one of them, repaint it
    for (const PageViewItem *visibleItem : std::as_const(d->visibleItems)) {
        if (visibleItem->pageNumber() == pageNumber && visibleItem->isVisible()) {
            // update item's rectangle plus the little outline
            QRect expandedRect = visibleItem->croppedGeometry();
            // a PageViewItem is placed in the global page layout,
            // while we need to map its position in the viewport coordinates
            // (to get the correct area to repaint)
            expandedRect.translate(-contentAreaPosition());
            expandedRect.adjust(-1, -1, 3, 3);
            viewport()->update(expandedRect);

            // if we were "zoom-dragging" do not overwrite the "zoom-drag" cursor
            if (cursor().shape() != Qt::SizeVerCursor) {
                // since the page has been regenerated below cursor, update it
                updateCursor();
            }
            break;
        }
    }
}

void PageView::notifyContentsCleared(int changedFlags)
{
    // if pixmaps were cleared, re-ask them
    if (changedFlags & DocumentObserver::Pixmap) {
        QMetaObject::invokeMethod(this, "slotRequestVisiblePixmaps", Qt::QueuedConnection);
    }
}

void PageView::notifyZoom(int factor)
{
    if (factor > 0) {
        updateZoom(ZoomIn);
    } else {
        updateZoom(ZoomOut);
    }
}

bool PageView::canUnloadPixmap(int pageNumber) const
{
    if (Okular::SettingsCore::memoryLevel() == Okular::SettingsCore::EnumMemoryLevel::Low || Okular::SettingsCore::memoryLevel() == Okular::SettingsCore::EnumMemoryLevel::Normal) {
        // if the item is visible, forbid unloading
        for (const PageViewItem *visibleItem : std::as_const(d->visibleItems)) {
            if (visibleItem->pageNumber() == pageNumber) {
                return false;
            }
        }
    } else {
        // forbid unloading of the visible items, and of the previous and next
        for (const PageViewItem *visibleItem : std::as_const(d->visibleItems)) {
            if (abs(visibleItem->pageNumber() - pageNumber) <= 1) {
                return false;
            }
        }
    }
    // if hidden premit unloading
    return true;
}

void PageView::notifyCurrentPageChanged(int previous, int current)
{
    if (previous != -1) {
        PageViewItem *item = d->items.at(previous);
        if (item) {
            const QHash<const Okular::Movie *, VideoWidget *> videoWidgetsList = item->videoWidgets();
            for (VideoWidget *videoWidget : videoWidgetsList) {
                videoWidget->pageLeft();
            }
        }

        // On close, run the widget scripts, needed for running animated PDF
        const Okular::Page *page = d->document->page(previous);
        const QList<Okular::Annotation *> annotations = page->annotations();
        for (Okular::Annotation *annotation : annotations) {
            if (annotation->subType() == Okular::Annotation::AWidget) {
                Okular::WidgetAnnotation *widgetAnnotation = static_cast<Okular::WidgetAnnotation *>(annotation);
                d->document->processAction(widgetAnnotation->additionalAction(Okular::Annotation::PageClosing));
            }
        }
    }

    if (current != -1) {
        PageViewItem *item = d->items.at(current);
        if (item) {
            const QHash<const Okular::Movie *, VideoWidget *> videoWidgetsList = item->videoWidgets();
            for (VideoWidget *videoWidget : videoWidgetsList) {
                videoWidget->pageEntered();
            }
        }

        // update zoom text and factor if in a ZoomFit/* zoom mode
        if (d->zoomMode != ZoomFixed) {
            updateZoomText();
        }

        // Opening any widget scripts, needed for running animated PDF
        const Okular::Page *page = d->document->page(current);
        const QList<Okular::Annotation *> annotations = page->annotations();
        for (Okular::Annotation *annotation : annotations) {
            if (annotation->subType() == Okular::Annotation::AWidget) {
                Okular::WidgetAnnotation *widgetAnnotation = static_cast<Okular::WidgetAnnotation *>(annotation);
                d->document->processAction(widgetAnnotation->additionalAction(Okular::Annotation::PageOpening));
            }
        }
    }

    // if the view is paged (or not continuous) and there is a selected annotation,
    // we call reset to avoid creating an artifact in the next page.
    if (!getContinuousMode()) {
        if (d->mouseAnnotation && d->mouseAnnotation->isFocused()) {
            d->mouseAnnotation->reset();
        }
    }
}

// END DocumentObserver inherited methods

// BEGIN View inherited methods
bool PageView::supportsCapability(ViewCapability capability) const
{
    switch (capability) {
    case Zoom:
    case ZoomModality:
    case Continuous:
    case ViewModeModality:
    case TrimMargins:
        return true;
    }
    return false;
}

Okular::View::CapabilityFlags PageView::capabilityFlags(ViewCapability capability) const
{
    switch (capability) {
    case Zoom:
    case ZoomModality:
    case Continuous:
    case ViewModeModality:
    case TrimMargins:
        return CapabilityRead | CapabilityWrite | CapabilitySerializable;
    }
    return NoFlag;
}

QVariant PageView::capability(ViewCapability capability) const
{
    switch (capability) {
    case Zoom:
        return d->zoomFactor;
    case ZoomModality:
        return d->zoomMode;
    case Continuous:
        return getContinuousMode();
    case ViewModeModality: {
        if (d->viewModeActionGroup) {
            const QList<QAction *> actions = d->viewModeActionGroup->actions();
            for (const QAction *action : actions) {
                if (action->isChecked()) {
                    return action->data();
                }
            }
        }
        return QVariant();
    }
    case TrimMargins:
        return d->aTrimMargins ? d->aTrimMargins->isChecked() : false;
    }
    return QVariant();
}

void PageView::setCapability(ViewCapability capability, const QVariant &option)
{
    switch (capability) {
    case Zoom: {
        bool ok = true;
        double factor = option.toDouble(&ok);
        if (ok && factor > 0.0) {
            d->zoomFactor = static_cast<float>(factor);
            updateZoom(ZoomRefreshCurrent);
        }
        break;
    }
    case ZoomModality: {
        bool ok = true;
        int mode = option.toInt(&ok);
        if (ok) {
            if (mode >= 0 && mode < 3) {
                updateZoom((ZoomMode)mode);
            }
        }
        break;
    }
    case ViewModeModality: {
        bool ok = true;
        int mode = option.toInt(&ok);
        if (ok) {
            if (mode >= 0 && mode < Okular::Settings::EnumViewMode::COUNT) {
                updateViewMode(mode);
            }
        }
        break;
    }
    case Continuous: {
        bool mode = option.toBool();
        d->aViewContinuous->setChecked(mode);
        break;
    }
    case TrimMargins: {
        bool value = option.toBool();
        d->aTrimMargins->setChecked(value);
        slotTrimMarginsToggled(value);
        break;
    }
    }
}

// END View inherited methods

// BEGIN widget events
bool PageView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == d->pdfEditInlineTextEdit) {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                finishPdfEditInlineTextEdit(false);
                return true;
            }
            if ((keyEvent->modifiers() & Qt::ControlModifier) && (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)) {
                finishPdfEditInlineTextEdit(true);
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            QTimer::singleShot(0, this, [this]() {
                finishPdfEditInlineTextEdit(true);
            });
        }
    }

    return QAbstractScrollArea::eventFilter(watched, event);
}

bool PageView::event(QEvent *event)
{
    if (event->type() == QEvent::Gesture) {
        return gestureEvent(static_cast<QGestureEvent *>(event));
    } else if (event->type() == QEvent::NativeGesture) {
        return nativeGestureEvent(static_cast<QNativeGestureEvent *>(event));
    }

    // do not stop the event
    return QAbstractScrollArea::event(event);
}

bool PageView::gestureEvent(QGestureEvent *event)
{
    QPinchGesture *pinch = static_cast<QPinchGesture *>(event->gesture(Qt::PinchGesture));

    if (pinch) {
        // Viewport zoom level at the moment where the pinch gesture starts.
        // The viewport zoom level _during_ the gesture will be this value
        // times the relative zoom reported by QGestureEvent.
        static qreal vanillaZoom = d->zoomFactor;

        if (pinch->state() == Qt::GestureStarted) {
            vanillaZoom = d->zoomFactor;
            d->pinchZoomActive = true;
            d->scroller->handleInput(QScroller::InputRelease, QPointF());
            d->scroller->stop();
        }

        const QPinchGesture::ChangeFlags changeFlags = pinch->changeFlags();

        // Zoom
        if (pinch->changeFlags() & QPinchGesture::ScaleFactorChanged) {
            zoomWithFixedCenter(ZoomRefreshCurrent, mapFromGlobal(pinch->centerPoint().toPoint()), vanillaZoom * pinch->totalScaleFactor());
        }

        // Count the number of 90-degree rotations we did since the start of the pinch gesture.
        // Otherwise a pinch turned to 90 degrees and held there will rotate the page again and again.
        static int rotations = 0;

        if (changeFlags & QPinchGesture::RotationAngleChanged) {
            // Rotation angle relative to the accumulated page rotations triggered by the current pinch
            // We actually turn at 80 degrees rather than at 90 degrees.  That's less strain on the hands.
            const qreal relativeAngle = pinch->rotationAngle() - rotations * 90;
            if (relativeAngle > 80) {
                slotRotateClockwise();
                rotations++;
            }
            if (relativeAngle < -80) {
                slotRotateCounterClockwise();
                rotations--;
            }
        }

        if (pinch->state() == Qt::GestureFinished || pinch->state() == Qt::GestureCanceled) {
            rotations = 0;
            d->pinchZoomActive = false;
            d->remainingScroll = QPointF(0.0, 0.0);
        }

        return true;
    }

    return false;
}

bool PageView::nativeGestureEvent(QNativeGestureEvent *event)
{
    if (event->gestureType() == Qt::BeginNativeGesture) {
        d->pinchZoomActive = true;
        d->scroller->handleInput(QScroller::InputRelease, QPointF());
        d->scroller->stop();
        return true;
    }
    if (event->gestureType() == Qt::ZoomNativeGesture) {
        zoomWithFixedCenter(ZoomRefreshCurrent, mapFromGlobal(QCursor::pos()), d->zoomFactor * (1 + event->value()));
        return true;
    }
    if (event->gestureType() == Qt::EndNativeGesture) {
        d->pinchZoomActive = false;
        d->remainingScroll = QPointF(0.0, 0.0);
        return true;
    }
    return false;
}

void PageView::paintEvent(QPaintEvent *pe)
{
    const QPoint areaPos = contentAreaPosition();
    // create the rect into contents from the clipped screen rect
    QRect viewportRect = viewport()->rect();
    viewportRect.translate(areaPos);
    QRect contentsRect = pe->rect().translated(areaPos).intersected(viewportRect);
    if (!contentsRect.isValid()) {
        return;
    }

#ifdef PAGEVIEW_DEBUG
    qCDebug(OkularUiDebug) << "paintevent" << contentsRect;
#endif

    // create the screen painter. a pixel painted at contentsX,contentsY
    // appears to the top-left corner of the scrollview.
    QPainter screenPainter(viewport());
    // translate to simulate the scrolled content widget
    screenPainter.translate(-areaPos);

    // selectionRect is the normalized mouse selection rect
    QRect selectionRect = d->mouseSelectionRect;
    if (!selectionRect.isNull()) {
        selectionRect = selectionRect.normalized();
    }
    // selectionRectInternal without the border
    QRect selectionRectInternal = selectionRect;
    selectionRectInternal.adjust(1, 1, -1, -1);
    // color for blending
    QColor selBlendColor = (selectionRect.width() > 8 || selectionRect.height() > 8) ? d->mouseSelectionColor : Qt::red;

    // subdivide region into rects
    QRegion rgn = pe->region();
    // preprocess rects area to see if it worths or not using subdivision
    uint summedArea = 0;
    for (const QRect &r : rgn) {
        summedArea += r.width() * r.height();
    }
    // very elementary check: SUMj(Region[j].area) is less than boundingRect.area
    const bool useSubdivision = summedArea < (0.6 * contentsRect.width() * contentsRect.height());
    if (!useSubdivision) {
        rgn = contentsRect;
    }

    // iterate over the rects (only one loop if not using subdivision)
    for (const QRect &r : rgn) {
        if (useSubdivision) {
            // set 'contentsRect' to a part of the sub-divided region
            contentsRect = r.translated(areaPos).intersected(viewportRect);
            if (!contentsRect.isValid()) {
                continue;
            }
        }
#ifdef PAGEVIEW_DEBUG
        qCDebug(OkularUiDebug) << contentsRect;
#endif

        // note: this check will take care of all things requiring alpha blending (not only selection)
        bool wantCompositing = !selectionRect.isNull() && contentsRect.intersects(selectionRect);
        // also alpha-blend when there is a table selection...
        wantCompositing |= !d->tableSelectionParts.isEmpty();

        if (wantCompositing && Okular::Settings::enableCompositing()) {
            // create pixmap and open a painter over it (contents{left,top} becomes pixmap {0,0})
            QPixmap doubleBuffer(contentsRect.size() * devicePixelRatioF());
            doubleBuffer.setDevicePixelRatio(devicePixelRatioF());
            QPainter pixmapPainter(&doubleBuffer);

            pixmapPainter.translate(-contentsRect.left(), -contentsRect.top());

            // 1) Layer 0: paint items and clear bg on unpainted rects
            drawDocumentOnPainter(contentsRect, &pixmapPainter);
            // 2a) Layer 1a: paint (blend) transparent selection (rectangle)
            if (!selectionRect.isNull() && selectionRect.intersects(contentsRect) && !selectionRectInternal.contains(contentsRect)) {
                QRect blendRect = selectionRectInternal.intersected(contentsRect);
                // skip rectangles covered by the selection's border
                if (blendRect.isValid()) {
                    // grab current pixmap into a new one to colorize contents
                    QPixmap blendedPixmap(blendRect.width() * devicePixelRatioF(), blendRect.height() * devicePixelRatioF());
                    blendedPixmap.setDevicePixelRatio(devicePixelRatioF());
                    QPainter p(&blendedPixmap);

                    p.drawPixmap(0,
                                 0,
                                 doubleBuffer,
                                 (blendRect.left() - contentsRect.left()) * devicePixelRatioF(),
                                 (blendRect.top() - contentsRect.top()) * devicePixelRatioF(),
                                 blendRect.width() * devicePixelRatioF(),
                                 blendRect.height() * devicePixelRatioF());

                    QColor blCol = selBlendColor.darker(140);
                    blCol.setAlphaF(0.2);
                    p.fillRect(blendedPixmap.rect(), blCol);
                    p.end();
                    // copy the blended pixmap back to its place
                    pixmapPainter.drawPixmap(blendRect.left(), blendRect.top(), blendedPixmap);
                }
                // draw border (red if the selection is too small)
                pixmapPainter.setPen(selBlendColor);
                pixmapPainter.drawRect(selectionRect.adjusted(0, 0, -1, -1));
            }
            // 2b) Layer 1b: paint (blend) transparent selection (table)
            for (const TableSelectionPart &tsp : std::as_const(d->tableSelectionParts)) {
                QRect selectionPartRect = tsp.rectInItem.geometry(tsp.item->uncroppedWidth(), tsp.item->uncroppedHeight());
                selectionPartRect.translate(tsp.item->uncroppedGeometry().topLeft());
                QRect selectionPartRectInternal = selectionPartRect;
                selectionPartRectInternal.adjust(1, 1, -1, -1);
                if (!selectionPartRect.isNull() && selectionPartRect.intersects(contentsRect) && !selectionPartRectInternal.contains(contentsRect)) {
                    QRect blendRect = selectionPartRectInternal.intersected(contentsRect);
                    // skip rectangles covered by the selection's border
                    if (blendRect.isValid()) {
                        // grab current pixmap into a new one to colorize contents
                        QPixmap blendedPixmap(blendRect.width() * devicePixelRatioF(), blendRect.height() * devicePixelRatioF());
                        blendedPixmap.setDevicePixelRatio(devicePixelRatioF());
                        QPainter p(&blendedPixmap);
                        p.drawPixmap(0,
                                     0,
                                     doubleBuffer,
                                     (blendRect.left() - contentsRect.left()) * devicePixelRatioF(),
                                     (blendRect.top() - contentsRect.top()) * devicePixelRatioF(),
                                     blendRect.width() * devicePixelRatioF(),
                                     blendRect.height() * devicePixelRatioF());

                        QColor blCol = d->mouseSelectionColor.darker(140);
                        blCol.setAlphaF(0.2);
                        p.fillRect(blendedPixmap.rect(), blCol);
                        p.end();
                        // copy the blended pixmap back to its place
                        pixmapPainter.drawPixmap(blendRect.left(), blendRect.top(), blendedPixmap);
                    }
                    // draw border (red if the selection is too small)
                    pixmapPainter.setPen(d->mouseSelectionColor);
                    pixmapPainter.drawRect(selectionPartRect.adjusted(0, 0, -1, -1));
                }
            }
            drawTableDividers(&pixmapPainter);
            // 3a) Layer 1: give annotator painting control
            if (d->annotator && d->annotator->routePaints(contentsRect)) {
                d->annotator->routePaint(&pixmapPainter, contentsRect);
            }
            // 3b) Layer 1: give mouseAnnotation painting control
            d->mouseAnnotation->routePaint(&pixmapPainter, contentsRect);

            // 4) Layer 2: overlays
            if (Okular::Settings::debugDrawBoundaries()) {
                pixmapPainter.setPen(Qt::blue);
                pixmapPainter.drawRect(contentsRect);
            }

            // finish painting and draw contents
            pixmapPainter.end();
            screenPainter.drawPixmap(contentsRect.left(), contentsRect.top(), doubleBuffer);
        } else {
            // 1) Layer 0: paint items and clear bg on unpainted rects
            drawDocumentOnPainter(contentsRect, &screenPainter);
            // 2a) Layer 1a: paint opaque selection (rectangle)
            if (!selectionRect.isNull() && selectionRect.intersects(contentsRect) && !selectionRectInternal.contains(contentsRect)) {
                screenPainter.setPen(palette().color(QPalette::Active, QPalette::Highlight).darker(110));
                screenPainter.drawRect(selectionRect);
            }
            // 2b) Layer 1b: paint opaque selection (table)
            for (const TableSelectionPart &tsp : std::as_const(d->tableSelectionParts)) {
                QRect selectionPartRect = tsp.rectInItem.geometry(tsp.item->uncroppedWidth(), tsp.item->uncroppedHeight());
                selectionPartRect.translate(tsp.item->uncroppedGeometry().topLeft());
                QRect selectionPartRectInternal = selectionPartRect;
                selectionPartRectInternal.adjust(1, 1, -1, -1);
                if (!selectionPartRect.isNull() && selectionPartRect.intersects(contentsRect) && !selectionPartRectInternal.contains(contentsRect)) {
                    screenPainter.setPen(palette().color(QPalette::Active, QPalette::Highlight).darker(110));
                    screenPainter.drawRect(selectionPartRect);
                }
            }
            drawTableDividers(&screenPainter);
            // 3a) Layer 1: give annotator painting control
            if (d->annotator && d->annotator->routePaints(contentsRect)) {
                d->annotator->routePaint(&screenPainter, contentsRect);
            }
            // 3b) Layer 1: give mouseAnnotation painting control
            d->mouseAnnotation->routePaint(&screenPainter, contentsRect);

            // 4) Layer 2: overlays
            if (Okular::Settings::debugDrawBoundaries()) {
                screenPainter.setPen(Qt::red);
                screenPainter.drawRect(contentsRect);
            }
        }
    }
}

void PageView::drawTableDividers(QPainter *screenPainter)
{
    if (!d->tableSelectionParts.isEmpty()) {
        screenPainter->setPen(d->mouseSelectionColor.darker());
        if (d->tableDividersGuessed) {
            QPen p = screenPainter->pen();
            p.setStyle(Qt::DashLine);
            screenPainter->setPen(p);
        }
        for (const TableSelectionPart &tsp : std::as_const(d->tableSelectionParts)) {
            QRect selectionPartRect = tsp.rectInItem.geometry(tsp.item->uncroppedWidth(), tsp.item->uncroppedHeight());
            selectionPartRect.translate(tsp.item->uncroppedGeometry().topLeft());
            QRect selectionPartRectInternal = selectionPartRect;
            selectionPartRectInternal.adjust(1, 1, -1, -1);
            for (double col : std::as_const(d->tableSelectionCols)) {
                if (col >= tsp.rectInSelection.left && col <= tsp.rectInSelection.right) {
                    col = (col - tsp.rectInSelection.left) / (tsp.rectInSelection.right - tsp.rectInSelection.left);
                    const int x = selectionPartRect.left() + col * selectionPartRect.width() + 0.5;
                    screenPainter->drawLine(x, selectionPartRectInternal.top(), x, selectionPartRectInternal.top() + selectionPartRectInternal.height());
                }
            }
            for (double row : std::as_const(d->tableSelectionRows)) {
                if (row >= tsp.rectInSelection.top && row <= tsp.rectInSelection.bottom) {
                    row = (row - tsp.rectInSelection.top) / (tsp.rectInSelection.bottom - tsp.rectInSelection.top);
                    const int y = selectionPartRect.top() + row * selectionPartRect.height() + 0.5;
                    screenPainter->drawLine(selectionPartRectInternal.left(), y, selectionPartRectInternal.left() + selectionPartRectInternal.width(), y);
                }
            }
        }
    }
}

void PageView::resizeEvent(QResizeEvent *e)
{
    if (d->items.isEmpty()) {
        resizeContentArea(e->size());
        updatePdfEditFloatingWidgets();
        return;
    }

    if ((d->zoomMode == ZoomFitWidth || d->zoomMode == ZoomFitAuto) && !verticalScrollBar()->isVisible() && qAbs(e->oldSize().height() - e->size().height()) < verticalScrollBar()->width() && d->verticalScrollBarVisible) {
        // this saves us from infinite resizing loop because of scrollbars appearing and disappearing
        // see bug 160628 for more info
        // TODO looks are still a bit ugly because things are left uncentered
        // but better a bit ugly than unusable
        d->verticalScrollBarVisible = false;
        resizeContentArea(e->size());
        updatePdfEditFloatingWidgets();
        return;
    } else if (d->zoomMode == ZoomFitAuto && !horizontalScrollBar()->isVisible() && qAbs(e->oldSize().width() - e->size().width()) < horizontalScrollBar()->height() && d->horizontalScrollBarVisible) {
        // this saves us from infinite resizing loop because of scrollbars appearing and disappearing
        // TODO looks are still a bit ugly because things are left uncentered
        // but better a bit ugly than unusable
        d->horizontalScrollBarVisible = false;
        resizeContentArea(e->size());
        updatePdfEditFloatingWidgets();
        return;
    }

    if (d->pinchZoomActive) {
        // if we make a continuous zooming with pinch gesture or mouse, we call delayedResizeEvent() directly.
        delayedResizeEvent();
    } else {
        // start a timer that will refresh the pixmap after 0.2s
        d->delayResizeEventTimer->start(200);
    }

    d->verticalScrollBarVisible = verticalScrollBar()->isVisible();
    d->horizontalScrollBarVisible = horizontalScrollBar()->isVisible();

    notifyAnnotationWindowsAboutViewportBoundsChange();
    updatePdfEditFloatingWidgets();
}

void PageView::keyPressEvent(QKeyEvent *e)
{
    // Ignore ESC key press to send to shell.cpp
    if (e->key() != Qt::Key_Escape) {
        e->accept();
    } else {
        e->ignore();
    }

    // if performing a selection or dyn zooming, disable keys handling
    if ((d->mouseSelecting && e->key() != Qt::Key_Escape) || (QApplication::mouseButtons() & Qt::MiddleButton)) {
        return;
    }

    if (d->pageOrganizerMode) {
        if (e->matches(QKeySequence::SelectAll) && d->document) {
            d->pageOrganizerSelectedPages.clear();
            for (int page = 1; page <= static_cast<int>(d->document->pages()); ++page) {
                d->pageOrganizerSelectedPages.insert(page);
            }
            d->pageOrganizerLastSelectedPage = 1;
            d->pageOrganizerActivePage = static_cast<int>(d->document->currentPage()) + 1;
            updatePageOrganizerSelectionActions();
            viewport()->update();
            return;
        }
        if (e->key() == Qt::Key_Delete) {
            deleteSelectedPages();
            return;
        }
        if (e->key() == Qt::Key_Escape && !d->pageOrganizerSelectedPages.isEmpty()) {
            clearPageOrganizerSelection();
            return;
        }
    }

    if (d->pdfEditMode) {
        if (e->matches(QKeySequence::SelectAll)) {
            selectAllPdfEditItems();
            return;
        }
        if (e->matches(QKeySequence::Copy)) {
            copySelectedPdfEditItems();
            return;
        }
        if (e->matches(QKeySequence::Paste)) {
            pastePdfEditItems();
            return;
        }
        if (e->key() == Qt::Key_Delete) {
            deleteSelectedPdfEditItem();
            return;
        }
        if (e->matches(QKeySequence::Undo)) {
            undoPdfEdit();
            return;
        }
        if (e->matches(QKeySequence::Redo)) {
            redoPdfEdit();
            return;
        }
        if (e->matches(QKeySequence::Save)) {
            savePdfEditOperations();
            return;
        }
        if (e->key() == Qt::Key_Escape && d->pdfEditModel.hasSelection()) {
            d->pdfEditModel.clearSelection();
            updatePdfEditActions();
            viewport()->update();
            return;
        }
    }

    // move/scroll page by using keys
    // When the shift key is held down, scroll ten times faster
    int stepsize = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
    switch (e->key()) {
    case Qt::Key_J:
    case Qt::Key_Down:
        slotScrollDown(stepsize /* go down 1 step */);
        break;

    case Qt::Key_PageDown:
        slotScrollDown();
        break;

    case Qt::Key_K:
    case Qt::Key_Up:
        slotScrollUp(stepsize /* go up 1 step */);
        break;

    case Qt::Key_PageUp:
    case Qt::Key_Backspace:
        slotScrollUp();
        break;

    case Qt::Key_Left:
    case Qt::Key_H:
        if (horizontalScrollBar()->maximum() == 0) {
            // if we cannot scroll we go to the previous page vertically
            int next_page = d->document->currentPage() - viewColumns();
            d->document->setViewportPage(next_page);
        } else {
            d->scroller->scrollTo(d->scroller->finalPosition() + QPoint(-stepsize * horizontalScrollBar()->singleStep(), 0), d->currentShortScrollDuration);
        }
        break;
    case Qt::Key_Right:
    case Qt::Key_L:
        if (horizontalScrollBar()->maximum() == 0) {
            // if we cannot scroll we advance the page vertically
            int next_page = d->document->currentPage() + viewColumns();
            d->document->setViewportPage(next_page);
        } else {
            d->scroller->scrollTo(d->scroller->finalPosition() + QPoint(stepsize * horizontalScrollBar()->singleStep(), 0), d->currentShortScrollDuration);
        }
        break;
    case Qt::Key_Escape:
        Q_EMIT escPressed();
        selectionClear(d->tableDividersGuessed ? ClearOnlyDividers : ClearAllSelection);
        d->mousePressPos = QPointF();
        if (d->aPrevAction) {
            d->aPrevAction->trigger();
            d->aPrevAction = nullptr;
        }
        d->mouseAnnotation->routeKeyPressEvent(e);
        break;
    case Qt::Key_Delete:
        d->mouseAnnotation->routeKeyPressEvent(e);
        break;
    case Qt::Key_Shift:
    case Qt::Key_Control:
        if (d->autoScrollTimer) {
            if (d->autoScrollTimer->isActive()) {
                d->autoScrollTimer->stop();
            } else {
                slotAutoScroll();
            }
            return;
        }
        // fallthrough
    default:
        e->ignore();
        return;
    }
    // if a known key has been pressed, stop scrolling the page
    if (d->autoScrollTimer) {
        d->scrollIncrement = 0;
        d->autoScrollTimer->stop();
    }
}

void PageView::keyReleaseEvent(QKeyEvent *e)
{
    e->accept();

    if (d->annotator && d->annotator->active()) {
        if (d->annotator->routeKeyEvent(e)) {
            return;
        }
    }

    if (e->key() == Qt::Key_Escape && d->autoScrollTimer) {
        d->scrollIncrement = 0;
        d->autoScrollTimer->stop();
    }

    if (e->key() == Qt::Key_Control) {
        continuousZoomEnd();
    }
}

void PageView::inputMethodEvent(QInputMethodEvent *e)
{
    Q_UNUSED(e)
}

void PageView::tabletEvent(QTabletEvent *e)
{
    // Ignore tablet events that we don't care about
    if (!(e->type() == QEvent::TabletPress || e->type() == QEvent::TabletRelease || e->type() == QEvent::TabletMove)) {
        e->ignore();
        return;
    }

    // Determine pen state
    bool penReleased = false;
    if (e->type() == QEvent::TabletPress) {
        d->penDown = true;
    }
    if (e->type() == QEvent::TabletRelease) {
        d->penDown = false;
        penReleased = true;
    }

    // If we're editing an annotation and the tablet pen is either down or just released
    // then dispatch event to annotator
    if (d->annotator && d->annotator->active() && (d->penDown || penReleased)) {
        // accept the event, otherwise it comes back as a mouse event
        e->accept();

        const QPointF eventPos = contentAreaPoint(e->position());
        PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        const QPoint localOriginInGlobal = mapToGlobal(QPoint(0, 0));

        // routeTabletEvent will accept or ignore event as appropriate
        d->annotator->routeTabletEvent(e, pageItem, localOriginInGlobal);
    } else {
        e->ignore();
    }
}

void PageView::continuousZoom(double delta)
{
    if (delta) {
        d->zoomFactor *= (1.0 + (delta / 500.0));
        d->blockPixmapsRequest = true;
        updateZoom(ZoomRefreshCurrent);
        d->blockPixmapsRequest = false;
        viewport()->update();
    }
}

void PageView::continuousZoomEnd()
{
    // request pixmaps since it was disabled during drag
    slotRequestVisiblePixmaps();

    // the cursor may now be over a link.. update it
    updateCursor();
    updatePdfEditFloatingWidgets();
}

void PageView::mouseMoveEvent(QMouseEvent *e)
{
    d->previousMouseMovePos = e->globalPosition();

    // don't perform any mouse action when no document is shown
    if (d->items.isEmpty()) {
        return;
    }

    // if holding mouse mid button, perform zoom
    if (e->buttons() & Qt::MiddleButton) {
        int deltaY = d->mouseMidLastY - e->globalPosition().y();
        d->mouseMidLastY = e->globalPosition().y();

        const float upperZoomLimit = d->document->supportsTiles() ? 99.99 : 3.99;

        // Wrap mouse cursor
        if (Okular::Settings::dragBeyondScreenEdges()) {
            Qt::Edges wrapEdges;
            wrapEdges.setFlag(Qt::TopEdge, d->zoomFactor < upperZoomLimit);
            wrapEdges.setFlag(Qt::BottomEdge, d->zoomFactor > 0.101);

            deltaY += CursorWrapHelper::wrapCursor(e->globalPosition().toPoint(), wrapEdges).y();
        }

        // update zoom level, perform zoom and redraw
        continuousZoom(deltaY);
        return;
    }

    const QPoint eventPos = contentAreaPoint(e->pos());

    if (d->pdfEditMode) {
        if (d->pdfEditDragging && (e->buttons() & Qt::LeftButton)) {
            PageViewItem *pageItem = nullptr;
            QPointF normalizedPoint;
            if (pdfEditNormalizedPointAt(eventPos, &pageItem, &normalizedPoint)) {
                const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
                if (selectedItem && selectedItem->canMove()) {
                    bool changed = false;
                    if (d->pdfEditDragHandle == PdfEditHandle::Move && selectedItem->canMove()) {
                        const QPointF dragOffset = d->pdfEditDragStartNormalizedPoint - d->pdfEditDragOriginalRect.topLeft();
                        const QRectF activeRect(normalizedPoint - dragOffset, d->pdfEditDragOriginalRect.size());
                        changed = d->pdfEditModel.moveSelectedToPage(pageItem->pageNumber() + 1, pdfEditSnappedRect(pageItem, activeRect, true));
                        d->pdfEditLastNormalizedPoint = normalizedPoint;
                    } else if (selectedItem->page == pageItem->pageNumber() + 1 && d->pdfEditDragHandle != PdfEditHandle::None) {
                        const QRectF resizedRect = pdfEditResizedRect(d->pdfEditDragOriginalRect, static_cast<int>(d->pdfEditDragHandle), normalizedPoint);
                        changed = d->pdfEditModel.setSelectedRect(pdfEditSnappedRect(pageItem, resizedRect, false));
                    }
                    if (changed) {
                        updatePdfEditActions();
                        viewport()->update();
                    }
                } else {
                    d->pdfEditDragging = false;
                    d->pdfEditDragHandle = PdfEditHandle::None;
                }
            }
            setCursor(d->pdfEditDragHandle == PdfEditHandle::Move ? Qt::SizeAllCursor : cursorForPdfEditHandle(d->pdfEditDragHandle));
            return;
        }

        d->pdfEditSnapGuides.clear();
        PageViewItem *pageItem = nullptr;
        QPointF normalizedPoint;
        if (pdfEditNormalizedPointAt(eventPos, &pageItem, &normalizedPoint) && d->pdfEditTool == PdfEditTool::Select) {
            const auto handle = static_cast<PdfEditHandle>(pdfEditHandleAt(pageItem, normalizedPoint));
            if (handle != PdfEditHandle::None) {
                setCursor(cursorForPdfEditHandle(handle));
            } else if (d->pdfEditModel.itemAt(pageItem->pageNumber() + 1, normalizedPoint) > 0) {
                setCursor(Qt::OpenHandCursor);
            } else {
                setCursor(Qt::ArrowCursor);
            }
        } else if (d->pdfEditTool == PdfEditTool::Select) {
            setCursor(Qt::ArrowCursor);
        } else {
            setCursor(Qt::CrossCursor);
        }
        return;
    }

    if (d->pageOrganizerMode && d->pageOrganizerDragSourcePage > 0 && (e->buttons() & Qt::LeftButton)) {
        if ((d->mousePressPos - e->globalPosition()).manhattanLength() >= QApplication::startDragDistance()) {
            setCursor(Qt::ClosedHandCursor);
            const PageViewItem *targetItem = pickItemOnPoint(eventPos.x(), eventPos.y());
            const int targetPage = targetItem ? targetItem->pageNumber() + 1 : -1;
            if (targetPage != d->pageOrganizerDropTargetPage) {
                d->pageOrganizerDropTargetPage = targetPage;
                viewport()->update();
            }
        }
        return;
    }

    if (d->pageOrganizerMode && d->pageOrganizerMarqueeSelecting && (e->buttons() & Qt::LeftButton)) {
        updatePageOrganizerMarqueeSelection(eventPos);
        setCursor(Qt::ArrowCursor);
        return;
    }

    // if we're editing an annotation, dispatch event to it
    if (d->annotator && d->annotator->active()) {
        PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        updateCursor(eventPos);
        d->annotator->routeMouseEvent(e, pageItem);
        return;
    }

    bool leftButton = (e->buttons() == Qt::LeftButton);
    bool rightButton = (e->buttons() == Qt::RightButton);

    PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
    switch (d->mouseMode) {
    case Okular::Settings::EnumMouseMode::Browse: {
        if (leftButton) {
            d->leftClickTimer.stop();
            if (d->mouseAnnotation->isActive()) {
                // if left button pressed and annotation is focused, forward move event
                d->mouseAnnotation->routeMouseMoveEvent(pageItem, eventPos, leftButton);
            }
            // drag page
            else {
                if (d->scroller->state() == QScroller::Inactive || d->scroller->state() == QScroller::Scrolling) {
                    d->mouseGrabOffset = QPoint(0, 0);

                    if (!d->pinchZoomActive) {
                        d->scroller->handleInput(QScroller::InputPress, e->pos(), e->timestamp() - 1);
                    }
                }

                setCursor(Qt::ClosedHandCursor);

                // Wrap mouse cursor
                if (Okular::Settings::dragBeyondScreenEdges()) {
                    Qt::Edges wrapEdges;
                    wrapEdges.setFlag(Qt::TopEdge, verticalScrollBar()->value() < verticalScrollBar()->maximum());
                    wrapEdges.setFlag(Qt::BottomEdge, verticalScrollBar()->value() > verticalScrollBar()->minimum());
                    wrapEdges.setFlag(Qt::LeftEdge, horizontalScrollBar()->value() < horizontalScrollBar()->maximum());
                    wrapEdges.setFlag(Qt::RightEdge, horizontalScrollBar()->value() > horizontalScrollBar()->minimum());

                    d->mouseGrabOffset -= CursorWrapHelper::wrapCursor(e->pos(), wrapEdges);
                }

                if (!d->pinchZoomActive) {
                    d->scroller->handleInput(QScroller::InputMove, e->pos() + d->mouseGrabOffset, e->timestamp());
                }
            }
        } else if (rightButton && !d->mousePressPos.isNull() && d->aMouseSelect) {
            // if mouse moves 5 px away from the press point, switch to 'selection'
            qreal deltaX = d->mousePressPos.x() - e->globalPosition().x(), deltaY = d->mousePressPos.y() - e->globalPosition().y();
            if (deltaX > 5 || deltaX < -5 || deltaY > 5 || deltaY < -5) {
                d->aPrevAction = d->aMouseNormal;
                d->aMouseSelect->trigger();
                QPoint newPos = eventPos + QPoint(deltaX, deltaY);
                selectionStart(newPos, palette().color(QPalette::Active, QPalette::Highlight).lighter(120), false);
                updateSelection(eventPos);
                break;
            }
        } else {
            /* Forward move events which are still not yet consumed by "mouse grab" or aMouseSelect */
            d->mouseAnnotation->routeMouseMoveEvent(pageItem, eventPos, leftButton);
            updateCursor();
        }
    } break;

    case Okular::Settings::EnumMouseMode::Zoom:
    case Okular::Settings::EnumMouseMode::RectSelect:
    case Okular::Settings::EnumMouseMode::TableSelect:
    case Okular::Settings::EnumMouseMode::TrimSelect:
        // set second corner of selection
        if (d->mouseSelecting) {
            updateSelection(eventPos);
            d->mouseOverLinkObject = nullptr;
        }
        d->mouseAnnotation->routeMouseMoveEvent(pageItem, eventPos, leftButton);
        updateCursor();
        break;

    case Okular::Settings::EnumMouseMode::Magnifier:
        if (e->buttons()) // if any button is pressed at all
        {
            moveMagnifier(e->pos());
            updateMagnifier(eventPos);
        }
        break;

    case Okular::Settings::EnumMouseMode::TextSelect:
        // if mouse moves 5 px away from the press point and the document supports text extraction, do 'textselection'
        if (!d->mouseTextSelecting && !d->mousePressPos.isNull() && d->document->supportsSearching() && ((eventPos - d->mouseSelectPos).manhattanLength() > 5)) {
            d->mouseTextSelecting = true;
        }
        d->mouseAnnotation->routeMouseMoveEvent(pageItem, eventPos, leftButton);
        updateSelection(eventPos);
        updateCursor();
        break;
    }
}

void PageView::mousePressEvent(QMouseEvent *e)
{
    // don't perform any mouse action when no document is shown
    if (d->items.isEmpty()) {
        return;
    }

    // if performing a selection or dyn zooming, disable mouse press
    if (d->mouseSelecting || (e->button() != Qt::MiddleButton && (e->buttons() & Qt::MiddleButton))) {
        return;
    }

    // if the page is scrolling, stop it
    if (d->autoScrollTimer) {
        d->scrollIncrement = 0;
        d->autoScrollTimer->stop();
    }

    // if pressing mid mouse button while not doing other things, begin 'continuous zoom' mode
    if (e->button() == Qt::MiddleButton) {
        d->mouseMidLastY = e->globalPosition().y();
        setCursor(Qt::SizeVerCursor);
        CursorWrapHelper::startDrag();
        return;
    }

    const QPoint eventPos = contentAreaPoint(e->pos());

    if (d->pdfEditMode) {
        d->mousePressPos = e->globalPosition();
        if (e->button() == Qt::LeftButton) {
            finishPdfEditInlineTextEdit(true);
            const bool multiSelectClick = e->modifiers().testFlag(Qt::ControlModifier) || e->modifiers().testFlag(Qt::MetaModifier);
            PageViewItem *pageItem = nullptr;
            QPointF normalizedPoint;
            if (!pdfEditNormalizedPointAt(eventPos, &pageItem, &normalizedPoint)) {
                if (!multiSelectClick) {
                    d->pdfEditModel.clearSelection();
                }
                d->pdfEditDragging = false;
                updatePdfEditActions();
                viewport()->update();
                return;
            }

            if (d->pdfEditTool == PdfEditTool::Select) {
                const int itemId = d->pdfEditModel.itemAt(pageItem->pageNumber() + 1, normalizedPoint);
                if (multiSelectClick) {
                    if (itemId > 0) {
                        d->pdfEditModel.toggleItemOrGroupSelection(itemId);
                        d->pdfEditDragging = false;
                        d->pdfEditDragHandle = PdfEditHandle::None;
                        updatePdfEditActions();
                        viewport()->update();
                    }
                    return;
                }

                const auto handle = static_cast<PdfEditHandle>(pdfEditHandleAt(pageItem, normalizedPoint));
                if (handle != PdfEditHandle::None) {
                    d->pdfEditDragging = true;
                    d->pdfEditDragHandle = handle;
                    d->pdfEditLastNormalizedPoint = normalizedPoint;
                    d->pdfEditDragStartNormalizedPoint = normalizedPoint;
                    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
                    d->pdfEditDragOriginalRect = selectedItem ? selectedItem->normalizedRect() : QRectF {};
                    d->pdfEditModel.beginBatchChange();
                    setCursor(cursorForPdfEditHandle(handle));
                } else if (itemId > 0) {
                    const QList<int> selectedIds = d->pdfEditModel.selectedIds();
                    if (selectedIds.contains(itemId)) {
                        d->pdfEditModel.activateSelectedItem(itemId);
                    } else {
                        d->pdfEditModel.selectItemOrGroup(itemId);
                    }
                    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
                    if (selectedItem && selectedItem->canMove()) {
                        d->pdfEditDragging = true;
                        d->pdfEditDragHandle = PdfEditHandle::Move;
                        d->pdfEditLastNormalizedPoint = normalizedPoint;
                        d->pdfEditDragStartNormalizedPoint = normalizedPoint;
                        d->pdfEditDragOriginalRect = selectedItem->normalizedRect();
                        d->pdfEditModel.beginBatchChange();
                        setCursor(cursorForPdfEditHandle(d->pdfEditDragHandle));
                    } else {
                        d->pdfEditDragging = false;
                        d->pdfEditDragHandle = PdfEditHandle::None;
                        d->pdfEditDragOriginalRect = QRectF {};
                        setCursor(Qt::OpenHandCursor);
                    }
                } else {
                    d->pdfEditModel.clearSelection();
                    d->pdfEditDragging = false;
                    d->pdfEditDragHandle = PdfEditHandle::None;
                    setCursor(Qt::ArrowCursor);
                }
                updatePdfEditActions();
                viewport()->update();
                return;
            }

            addPdfEditItemAt(pageItem, normalizedPoint);
            return;
        }

        if (e->button() == Qt::RightButton) {
            finishPdfEditInlineTextEdit(true);
            return;
        }
    }

    if (d->pageOrganizerMode && e->button() == Qt::LeftButton) {
        PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        if (pageItem) {
            d->mousePressPos = e->globalPosition();
            const int pageNumber = pageItem->pageNumber() + 1;
            selectPageOrganizerPage(pageNumber, e->modifiers());
            d->pageOrganizerDragSourcePage = pageNumber;
            setCursor(Qt::OpenHandCursor);
            return;
        }
        const bool addToSelection = e->modifiers().testFlag(Qt::ControlModifier) || e->modifiers().testFlag(Qt::MetaModifier);
        d->mousePressPos = e->globalPosition();
        d->pageOrganizerMarqueeSelecting = true;
        d->pageOrganizerMarqueeAddToSelection = addToSelection;
        d->pageOrganizerMarqueeStart = eventPos;
        d->pageOrganizerMarqueeBaseSelection = addToSelection ? d->pageOrganizerSelectedPages : QSet<int> {};
        d->pageOrganizerDragSourcePage = -1;
        d->pageOrganizerDropTargetPage = -1;
        d->mouseSelecting = true;
        d->mouseSelectionColor = palette().color(QPalette::Active, QPalette::Highlight).lighter(120);
        d->mouseSelectionRect = QRect(eventPos, eventPos).normalized();
        if (!addToSelection) {
            d->pageOrganizerSelectedPages.clear();
            d->pageOrganizerLastSelectedPage = -1;
            d->pageOrganizerActivePage = -1;
            updatePageOrganizerSelectionActions();
        }
        setCursor(Qt::ArrowCursor);
        viewport()->update();
        return;
    }

    // if we're editing an annotation, dispatch event to it
    if (d->annotator && d->annotator->active()) {
        d->scroller->stop();
        PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        d->annotator->routeMouseEvent(e, pageItem);
        return;
    }

    // trigger history navigation for additional mouse buttons
    if (e->button() == Qt::XButton1) {
        Q_EMIT mouseBackButtonClick();
        return;
    }
    if (e->button() == Qt::XButton2) {
        Q_EMIT mouseForwardButtonClick();
        return;
    }

    // update press / 'start drag' mouse position
    d->mousePressPos = e->globalPosition();
    CursorWrapHelper::startDrag();

    // handle mode dependent mouse press actions
    bool leftButton = e->button() == Qt::LeftButton, rightButton = e->button() == Qt::RightButton;

    //   Not sure we should erase the selection when clicking with left.
    if (d->mouseMode != Okular::Settings::EnumMouseMode::TextSelect) {
        textSelectionClear();
    }

    switch (d->mouseMode) {
    case Okular::Settings::EnumMouseMode::Browse: // drag start / click / link following
    {
        PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        if (leftButton) {
            if (pageItem) {
                d->mouseAnnotation->routeMousePressEvent(pageItem, eventPos);
            }

            if (!d->mouseOnRect) {
                d->mouseGrabOffset = QPoint(0, 0);
                if (!d->pinchZoomActive) {
                    d->scroller->handleInput(QScroller::InputPress, e->pos(), e->timestamp());
                }
                d->leftClickTimer.start(QApplication::doubleClickInterval() + 10);
            }
        }
    } break;

    case Okular::Settings::EnumMouseMode::Zoom: // set first corner of the zoom rect
        if (leftButton) {
            selectionStart(eventPos, palette().color(QPalette::Active, QPalette::Highlight), false);
        } else if (rightButton) {
            updateZoom(ZoomOut);
        }
        break;

    case Okular::Settings::EnumMouseMode::Magnifier:
        moveMagnifier(e->pos());
        d->magnifierView->show();
        updateMagnifier(eventPos);
        break;

    case Okular::Settings::EnumMouseMode::RectSelect: // set first corner of the selection rect
    case Okular::Settings::EnumMouseMode::TrimSelect:
        if (leftButton) {
            selectionStart(eventPos, palette().color(QPalette::Active, QPalette::Highlight).lighter(120), false);
        }
        break;
    case Okular::Settings::EnumMouseMode::TableSelect:
        if (leftButton) {
            if (d->tableSelectionParts.isEmpty()) {
                selectionStart(eventPos, palette().color(QPalette::Active, QPalette::Highlight).lighter(120), false);
            } else {
                QRect updatedRect;
                for (const TableSelectionPart &tsp : std::as_const(d->tableSelectionParts)) {
                    QRect selectionPartRect = tsp.rectInItem.geometry(tsp.item->uncroppedWidth(), tsp.item->uncroppedHeight());
                    selectionPartRect.translate(tsp.item->uncroppedGeometry().topLeft());

                    // This will update the whole table rather than just the added/removed divider
                    // (which can span more than one part).
                    updatedRect = updatedRect.united(selectionPartRect);

                    if (!selectionPartRect.contains(eventPos)) {
                        continue;
                    }

                    // At this point it's clear we're either adding or removing a divider manually, so obviously the user is happy with the guess (if any).
                    d->tableDividersGuessed = false;

                    // There's probably a neat trick to finding which edge it's closest to,
                    // but this way has the advantage of simplicity.
                    const int fromLeft = abs(selectionPartRect.left() - eventPos.x());
                    const int fromRight = abs(selectionPartRect.left() + selectionPartRect.width() - eventPos.x());
                    const int fromTop = abs(selectionPartRect.top() - eventPos.y());
                    const int fromBottom = abs(selectionPartRect.top() + selectionPartRect.height() - eventPos.y());
                    const int colScore = fromTop < fromBottom ? fromTop : fromBottom;
                    const int rowScore = fromLeft < fromRight ? fromLeft : fromRight;

                    if (colScore < rowScore) {
                        bool deleted = false;
                        for (int i = 0; i < d->tableSelectionCols.length(); i++) {
                            const double col = (d->tableSelectionCols[i] - tsp.rectInSelection.left) / (tsp.rectInSelection.right - tsp.rectInSelection.left);
                            const int colX = selectionPartRect.left() + col * selectionPartRect.width() + 0.5;
                            if (abs(colX - eventPos.x()) <= 3) {
                                d->tableSelectionCols.removeAt(i);
                                deleted = true;

                                break;
                            }
                        }
                        if (!deleted) {
                            double col = eventPos.x() - selectionPartRect.left();
                            col /= selectionPartRect.width(); // at this point, it's normalised within the part
                            col *= (tsp.rectInSelection.right - tsp.rectInSelection.left);
                            col += tsp.rectInSelection.left; // at this point, it's normalised within the whole table

                            d->tableSelectionCols.append(col);
                            std::sort(d->tableSelectionCols.begin(), d->tableSelectionCols.end());
                        }
                    } else {
                        bool deleted = false;
                        for (int i = 0; i < d->tableSelectionRows.length(); i++) {
                            const double row = (d->tableSelectionRows[i] - tsp.rectInSelection.top) / (tsp.rectInSelection.bottom - tsp.rectInSelection.top);
                            const int rowY = selectionPartRect.top() + row * selectionPartRect.height() + 0.5;
                            if (abs(rowY - eventPos.y()) <= 3) {
                                d->tableSelectionRows.removeAt(i);
                                deleted = true;

                                break;
                            }
                        }
                        if (!deleted) {
                            double row = eventPos.y() - selectionPartRect.top();
                            row /= selectionPartRect.height(); // at this point, it's normalised within the part
                            row *= (tsp.rectInSelection.bottom - tsp.rectInSelection.top);
                            row += tsp.rectInSelection.top; // at this point, it's normalised within the whole table

                            d->tableSelectionRows.append(row);
                            std::sort(d->tableSelectionRows.begin(), d->tableSelectionRows.end());
                        }
                    }
                }
                updatedRect.translate(-contentAreaPosition());
                viewport()->update(updatedRect);
            }
        } else if (rightButton && !d->tableSelectionParts.isEmpty()) {
            QMenu menu(this);
            QAction *copyToClipboard = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy")), i18n("Copy Table Contents to Clipboard"));

            const bool copyAllowed = d->document->isAllowed(Okular::AllowCopy);

            if (!copyAllowed) {
                copyToClipboard->setEnabled(false);
                copyToClipboard->setText(i18n("Copy forbidden by DRM"));
            }

            const QAction *choice = menu.exec(e->globalPosition().toPoint());
            if (choice == copyToClipboard) {
                copyTextSelection(TextCopyMode::AsProvided);
            }
        }
        break;
    case Okular::Settings::EnumMouseMode::TextSelect:
        d->mouseSelectPos = eventPos;
        if (!rightButton) {
            textSelectionClear();
        }
        break;
    }
}

void PageView::mouseReleaseEvent(QMouseEvent *e)
{
    // stop the drag scrolling
    d->dragScrollTimer.stop();

    d->leftClickTimer.stop();

    const bool leftButton = e->button() == Qt::LeftButton;
    const bool rightButton = e->button() == Qt::RightButton;

    if (d->mouseAnnotation->isActive() && leftButton) {
        // Just finished to move the annotation
        d->mouseAnnotation->routeMouseReleaseEvent();
    }

    // don't perform any mouse action when no document is shown..
    if (d->items.isEmpty()) {
        // ..except for right Clicks (emitted even it viewport is empty)
        if (e->button() == Qt::RightButton) {
            Q_EMIT rightClick(nullptr, e->globalPosition().toPoint());
        }
        return;
    }

    const QPoint eventPos = contentAreaPoint(e->pos());

    if (d->pdfEditMode) {
        if (rightButton) {
            PageViewItem *pageItem = nullptr;
            QPointF normalizedPoint;
            pdfEditNormalizedPointAt(eventPos, &pageItem, &normalizedPoint);
            showPdfEditContextMenu(pageItem, normalizedPoint, e->globalPosition().toPoint());
            return;
        }
        if (leftButton) {
            if (d->pdfEditDragging) {
                d->pdfEditModel.endBatchChange();
            }
            d->pdfEditDragging = false;
            d->pdfEditDragHandle = PdfEditHandle::None;
            d->pdfEditSnapGuides.clear();
            updatePdfEditActions();
            updateCursor(eventPos);
            return;
        }
    }

    if (d->pageOrganizerMode && rightButton) {
        PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        if (pageItem) {
            showPageOrganizerContextMenu(pageItem, e->globalPosition().toPoint());
        } else {
            clearPageOrganizerSelection();
        }
        return;
    }

    if (d->pageOrganizerMode && leftButton && d->pageOrganizerDragSourcePage > 0) {
        d->pageOrganizerDragSourcePage = -1;
        d->pageOrganizerDropTargetPage = -1;
        PageViewItem *targetItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        if (targetItem && (d->mousePressPos - e->globalPosition()).manhattanLength() >= QApplication::startDragDistance()) {
            const int targetPage = targetItem->pageNumber() + 1;
            if (!d->pageOrganizerSelectedPages.contains(targetPage)) {
                moveSelectedPagesAfterPage(targetPage);
            }
        }
        updateCursor(eventPos);
        viewport()->update();
        return;
    }

    if (d->pageOrganizerMode && leftButton && d->pageOrganizerMarqueeSelecting) {
        updatePageOrganizerMarqueeSelection(eventPos);
        clearPageOrganizerMarquee();
        updateCursor(eventPos);
        return;
    }

    // handle mode independent mid bottom zoom
    if (e->button() == Qt::MiddleButton) {
        continuousZoomEnd();
        return;
    }

    // if we're editing an annotation, dispatch event to it
    if (d->annotator && d->annotator->active()) {
        PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        d->annotator->routeMouseEvent(e, pageItem);
        return;
    }

    switch (d->mouseMode) {
    case Okular::Settings::EnumMouseMode::Browse: {
        if (!d->pinchZoomActive) {
            d->scroller->handleInput(QScroller::InputRelease, e->pos() + d->mouseGrabOffset, e->timestamp());
        }

        // return the cursor to its normal state after dragging
        if (cursor().shape() == Qt::ClosedHandCursor) {
            updateCursor(eventPos);
        }

        PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        const QPointF pressPos = contentAreaPoint(mapFromGlobal(d->mousePressPos));
        const PageViewItem *pageItemPressPos = pickItemOnPoint(pressPos.x(), pressPos.y());

        // if the mouse has not moved since the press, that's a -click-
        if (leftButton && pageItem && pageItem == pageItemPressPos && ((d->mousePressPos - e->globalPosition()).manhattanLength() < QApplication::startDragDistance())) {
            if (!mouseReleaseOverLink(d->mouseOverLinkObject) && (e->modifiers() == Qt::ShiftModifier)) {
                const double nX = pageItem->absToPageX(eventPos.x());
                const double nY = pageItem->absToPageY(eventPos.y());
                const Okular::ObjectRect *rect;
                // TODO: find a better way to activate the source reference "links"
                // for the moment they are activated with Shift + left click
                // Search the nearest source reference.
                rect = pageItem->page()->objectRect(Okular::ObjectRect::SourceRef, nX, nY, pageItem->uncroppedWidth(), pageItem->uncroppedHeight());
                if (!rect) {
                    static const double s_minDistance = 0.025; // FIXME?: empirical value?
                    double distance = 0.0;
                    rect = pageItem->page()->nearestObjectRect(Okular::ObjectRect::SourceRef, nX, nY, pageItem->uncroppedWidth(), pageItem->uncroppedHeight(), &distance);
                    // distance is distanceSqr, adapt it to a normalized value
                    distance = distance / (pow(pageItem->uncroppedWidth(), 2) + pow(pageItem->uncroppedHeight(), 2));
                    if (rect && (distance > s_minDistance)) {
                        rect = nullptr;
                    }
                }
                if (rect) {
                    if (const Okular::SourceReference *ref = static_cast<const Okular::SourceReference *>(rect->object())) {
                        d->document->processSourceReference(*ref);
                    }
                } else {
                    if (const Okular::SourceReference *ref = d->document->dynamicSourceReference(pageItem->pageNumber(), nX * pageItem->page()->width(), nY * pageItem->page()->height())) {
                        d->document->processSourceReference(*ref);
                        delete ref;
                    }
                }
            }
        } else if (rightButton && !d->mouseAnnotation->isModified()) {
            if (pageItem && pageItem == pageItemPressPos && ((d->mousePressPos - e->globalPosition()).manhattanLength() < QApplication::startDragDistance())) {
                QMenu *menu = createProcessLinkMenu(pageItem, eventPos);

                const QRect &itemRect = pageItem->uncroppedGeometry();
                const double nX = pageItem->absToPageX(eventPos.x());
                const double nY = pageItem->absToPageY(eventPos.y());

                const QList<const Okular::ObjectRect *> annotRects = pageItem->page()->objectRects(Okular::ObjectRect::OAnnotation, nX, nY, itemRect.width(), itemRect.height());

                AnnotationPopup annotPopup(d->document, AnnotationPopup::MultiAnnotationMode, this);
                // Do not move annotPopup inside the if, it needs to live until menu->exec()
                if (!annotRects.isEmpty()) {
                    for (const Okular::ObjectRect *annotRect : annotRects) {
                        Okular::Annotation *ann = static_cast<const Okular::AnnotationObjectRect *>(annotRect)->annotation();
                        if (ann && (ann->subType() != Okular::Annotation::AWidget)) {
                            annotPopup.addAnnotation(ann, pageItem->pageNumber());
                        }
                    }

                    connect(&annotPopup, &AnnotationPopup::openAnnotationWindow, this, &PageView::openAnnotationWindow);

                    if (!menu) {
                        menu = new QMenu(this);
                    }
                    annotPopup.addActionsToMenu(menu);
                }

                if (menu) {
                    menu->exec(e->globalPosition().toPoint());
                    menu->deleteLater();
                } else {
                    // a link can move us to another page or even to another document, there's no point in trying to
                    //  process the click on the image once we have processes the click on the link
                    const Okular::ObjectRect *rect = pageItem->page()->objectRect(Okular::ObjectRect::Image, nX, nY, itemRect.width(), itemRect.height());
                    if (rect) {
                        // handle right click over a image
                    } else {
                        // right click (if not within 5 px of the press point, the mode
                        // had been already changed to 'Selection' instead of 'Normal')
                        Q_EMIT rightClick(pageItem->page(), e->globalPosition().toPoint());
                    }
                }
            } else {
                // right click (if not within 5 px of the press point, the mode
                // had been already changed to 'Selection' instead of 'Normal')
                Q_EMIT rightClick(pageItem ? pageItem->page() : nullptr, e->globalPosition().toPoint());
            }
        }
    } break;

    case Okular::Settings::EnumMouseMode::Zoom:
        // if a selection rect has been defined, zoom into it
        if (leftButton && d->mouseSelecting) {
            QRect selRect = d->mouseSelectionRect.normalized();
            if (selRect.width() <= 8 && selRect.height() <= 8) {
                selectionClear();
                break;
            }

            // find out new zoom ratio and normalized view center (relative to the contentsRect)
            double zoom = qMin((double)viewport()->width() / (double)selRect.width(), (double)viewport()->height() / (double)selRect.height());
            double nX = (double)(selRect.left() + selRect.right()) / (2.0 * (double)contentAreaWidth());
            double nY = (double)(selRect.top() + selRect.bottom()) / (2.0 * (double)contentAreaHeight());

            const float upperZoomLimit = d->document->supportsTiles() ? 100.0 : 4.0;
            if (d->zoomFactor <= upperZoomLimit || zoom <= 1.0) {
                d->zoomFactor *= zoom;
                viewport()->setUpdatesEnabled(false);
                updateZoom(ZoomRefreshCurrent);
                viewport()->setUpdatesEnabled(true);
            }

            // recenter view and update the viewport
            center((int)(nX * contentAreaWidth()), (int)(nY * contentAreaHeight()));
            viewport()->update();

            // hide message box and delete overlay window
            selectionClear();
        }
        break;

    case Okular::Settings::EnumMouseMode::Magnifier:
        d->magnifierView->hide();
        break;

    case Okular::Settings::EnumMouseMode::TrimSelect: {
        // if it is a left release checks if is over a previous link press
        if (leftButton && mouseReleaseOverLink(d->mouseOverLinkObject)) {
            selectionClear();
            break;
        }

        // if mouse is released and selection is null this is a rightClick
        if (rightButton && !d->mouseSelecting) {
            break;
        }
        const PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        // ensure end point rests within a page, or ignore
        if (!pageItem) {
            break;
        }
        QRect selectionRect = d->mouseSelectionRect.normalized();

        double nLeft = pageItem->absToPageX(selectionRect.left());
        double nRight = pageItem->absToPageX(selectionRect.right());
        double nTop = pageItem->absToPageY(selectionRect.top());
        double nBottom = pageItem->absToPageY(selectionRect.bottom());
        if (nLeft < 0) {
            nLeft = 0;
        }
        if (nTop < 0) {
            nTop = 0;
        }
        if (nRight > 1) {
            nRight = 1;
        }
        if (nBottom > 1) {
            nBottom = 1;
        }
        d->trimBoundingBox = Okular::NormalizedRect(nLeft, nTop, nRight, nBottom);

        // Trim Selection successfully done, hide prompt
        d->messageWindow->hide();

        // clear widget selection and invalidate rect
        selectionClear();

        // When Trim selection bbox interaction is over, we should switch to another mousemode.
        if (d->aPrevAction) {
            d->aPrevAction->trigger();
            d->aPrevAction = nullptr;
        } else {
            d->aMouseNormal->trigger();
        }

        // with d->trimBoundingBox defined, redraw for trim to take visual effect
        if (d->document->pages() > 0) {
            slotRelayoutPages();
            slotRequestVisiblePixmaps(); // TODO: slotRelayoutPages() may have done this already!
        }

        break;
    }
    case Okular::Settings::EnumMouseMode::RectSelect: {
        // if it is a left release checks if is over a previous link press
        if (leftButton && mouseReleaseOverLink(d->mouseOverLinkObject)) {
            selectionClear();
            break;
        }

        // if mouse is released and selection is null this is a rightClick
        if (rightButton && !d->mouseSelecting) {
            const PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
            Q_EMIT rightClick(pageItem ? pageItem->page() : nullptr, e->globalPosition().toPoint());
            break;
        }

        // if a selection is defined, display a popup
        if ((!leftButton && !d->aPrevAction) || (!rightButton && d->aPrevAction) || !d->mouseSelecting) {
            break;
        }

        QRect selectionRect = d->mouseSelectionRect.normalized();
        if (selectionRect.width() <= 8 && selectionRect.height() <= 8) {
            selectionClear();
            if (d->aPrevAction) {
                d->aPrevAction->trigger();
                d->aPrevAction = nullptr;
            }
            break;
        }

        // if we support text generation
        QString selectedText;
        if (d->document->supportsSearching()) {
            // grab text in selection by extracting it from all intersected pages
            const Okular::Page *okularPage = nullptr;
            for (const PageViewItem *item : std::as_const(d->items)) {
                if (!item->isVisible()) {
                    continue;
                }

                const QRect &itemRect = item->croppedGeometry();
                if (selectionRect.intersects(itemRect)) {
                    // request the textpage if there isn't one
                    okularPage = item->page();
                    qCDebug(OkularUiDebug) << "checking if page" << item->pageNumber() << "has text:" << okularPage->hasTextPage();
                    if (!okularPage->hasTextPage()) {
                        d->document->requestTextPage(okularPage->number());
                    }
                    // grab text in the rect that intersects itemRect
                    QRect relativeRect = selectionRect.intersected(itemRect);
                    relativeRect.translate(-item->uncroppedGeometry().topLeft());
                    Okular::RegularAreaRect rects;
                    rects.append(Okular::NormalizedRect(relativeRect, item->uncroppedWidth(), item->uncroppedHeight()));
                    selectedText += okularPage->text(&rects);
                }
            }
        }

        // popup that ask to copy:text and copy/save:image
        QMenu menu(this);
        menu.setObjectName(QStringLiteral("PopupMenu"));
        QAction *textToClipboard = nullptr;
        QAction *textWithoutLineBreaksToClipboard = nullptr;
#if HAVE_SPEECH
        const QAction *speakText = nullptr;
#endif
        const QAction *imageToClipboard = nullptr;
        const QAction *imageToFile = nullptr;
        if (d->document->supportsSearching() && !selectedText.isEmpty()) {
            menu.addAction(new OKMenuTitle(&menu, i18np("Text (1 character)", "Text (%1 characters)", selectedText.length())));
            textToClipboard = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy")), i18n("Copy to Clipboard"));
            textToClipboard->setObjectName(QStringLiteral("CopyTextToClipboard"));
            textWithoutLineBreaksToClipboard = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-copy-without-line-breaks")), i18n("Copy Text (Without line breaks)"));
            textWithoutLineBreaksToClipboard->setObjectName(QStringLiteral("CopyTextWithoutLineBreaksToClipboard"));
            bool copyAllowed = d->document->isAllowed(Okular::AllowCopy);
            if (!copyAllowed) {
                textToClipboard->setEnabled(false);
                textToClipboard->setText(i18n("Copy forbidden by DRM"));
                textWithoutLineBreaksToClipboard->setEnabled(false);
                textWithoutLineBreaksToClipboard->setText(i18n("Copy forbidden by DRM"));
            }
#if HAVE_SPEECH
            if (Okular::Settings::useTTS()) {
                speakText = menu.addAction(QIcon::fromTheme(QStringLiteral("text-speak")), i18n("Speak Text"));
            }
#endif
            if (copyAllowed) {
                addSearchWithinDocumentAction(&menu, selectedText);
                addWebShortcutsMenu(&menu, selectedText);
                addAiTranslationActions(&menu, selectedText);
            }
        }
        menu.addAction(new OKMenuTitle(&menu, i18n("Image (%1 × %2 pixels)", selectionRect.width(), selectionRect.height())));
        imageToClipboard = menu.addAction(QIcon::fromTheme(QStringLiteral("image-x-generic")), i18n("Copy to Clipboard"));
        imageToFile = menu.addAction(QIcon::fromTheme(QStringLiteral("document-save")), i18n("Save to File…"));
        const QAction *choice = menu.exec(e->globalPosition().toPoint());
        // check if the user really selected an action
        if (choice) {
            // IMAGE operation chosen
            if (choice == imageToClipboard || choice == imageToFile) {
                // renders page into a pixmap
                QPixmap copyPix(selectionRect.width(), selectionRect.height());
                QPainter copyPainter(&copyPix);
                copyPainter.translate(-selectionRect.left(), -selectionRect.top());
                drawDocumentOnPainter(selectionRect, &copyPainter);
                copyPainter.end();

                if (choice == imageToClipboard) {
                    // [2] copy pixmap to clipboard
                    QClipboard *cb = QApplication::clipboard();
                    cb->setPixmap(copyPix, QClipboard::Clipboard);
                    if (cb->supportsSelection()) {
                        cb->setPixmap(copyPix, QClipboard::Selection);
                    }
                    d->messageWindow->display(i18n("Image [%1 × %2] copied to clipboard.", copyPix.width(), copyPix.height()));
                } else if (choice == imageToFile) {
                    // [3] save pixmap to file
                    QString fileName = QFileDialog::getSaveFileName(this, i18n("Save file"), QString(), i18n("Images (*.png *.jpeg)"));
                    if (fileName.isEmpty()) {
                        d->messageWindow->display(i18n("File not saved."), QString(), PageViewMessage::Warning);
                    } else {
                        QMimeDatabase db;
                        QMimeType mime = db.mimeTypeForUrl(QUrl::fromLocalFile(fileName));
                        QString type;
                        if (!mime.isDefault()) {
                            type = QStringLiteral("PNG");
                        } else {
                            type = mime.name().section(QLatin1Char('/'), -1).toUpper();
                        }
                        copyPix.save(fileName, qPrintable(type));
                        d->messageWindow->display(i18n("Image [%1 × %2] saved to %3 file.", copyPix.width(), copyPix.height(), type));
                    }
                }
            }
            // TEXT operation chosen
            else {
                if (choice == textToClipboard) {
                    // [1.1] copy text to clipboard
                    QClipboard *cb = QApplication::clipboard();
                    cb->setText(selectedText, QClipboard::Clipboard);
                    if (cb->supportsSelection()) {
                        cb->setText(selectedText, QClipboard::Selection);
                    }
                } else if (choice == textWithoutLineBreaksToClipboard) {
                    // [1.2] copy text without line breaks to clipboard
                    QClipboard *cb = QApplication::clipboard();
                    cb->setText(Okular::removeLineBreaks(selectedText), QClipboard::Clipboard);
                    if (cb->supportsSelection()) {
                        cb->setText(Okular::removeLineBreaks(selectedText), QClipboard::Selection);
                    }
                }
#if HAVE_SPEECH
                else if (choice == speakText) {
                    // [2] speech selection using TTS
                    d->tts()->say(selectedText);
                }
#endif
            }
        }
        // clear widget selection and invalidate rect
        selectionClear();

        // restore previous action if came from it using right button
        if (d->aPrevAction) {
            d->aPrevAction->trigger();
            d->aPrevAction = nullptr;
        }
    } break;

    case Okular::Settings::EnumMouseMode::TableSelect: {
        // if it is a left release checks if is over a previous link press
        if (leftButton && mouseReleaseOverLink(d->mouseOverLinkObject)) {
            selectionClear();
            break;
        }

        // if mouse is released and selection is null this is a rightClick
        if (rightButton && !d->mouseSelecting) {
            const PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
            Q_EMIT rightClick(pageItem ? pageItem->page() : nullptr, e->globalPosition().toPoint());
            break;
        }

        QRect selectionRect = d->mouseSelectionRect.normalized();
        if (selectionRect.width() <= 8 && selectionRect.height() <= 8 && d->tableSelectionParts.isEmpty()) {
            selectionClear();
            if (d->aPrevAction) {
                d->aPrevAction->trigger();
                d->aPrevAction = nullptr;
            }
            break;
        }

        if (d->mouseSelecting) {
            // break up the selection into page-relative pieces
            d->tableSelectionParts.clear();
            const Okular::Page *okularPage = nullptr;
            for (PageViewItem *item : std::as_const(d->items)) {
                if (!item->isVisible()) {
                    continue;
                }

                const QRect &itemRect = item->croppedGeometry();
                if (selectionRect.intersects(itemRect)) {
                    // request the textpage if there isn't one
                    okularPage = item->page();
                    qCDebug(OkularUiDebug) << "checking if page" << item->pageNumber() << "has text:" << okularPage->hasTextPage();
                    if (!okularPage->hasTextPage()) {
                        d->document->requestTextPage(okularPage->number());
                    }
                    // grab text in the rect that intersects itemRect
                    QRect rectInItem = selectionRect.intersected(itemRect);
                    rectInItem.translate(-item->uncroppedGeometry().topLeft());
                    QRect rectInSelection = selectionRect.intersected(itemRect);
                    rectInSelection.translate(-selectionRect.topLeft());
                    d->tableSelectionParts.append(
                        TableSelectionPart(item, Okular::NormalizedRect(rectInItem, item->uncroppedWidth(), item->uncroppedHeight()), Okular::NormalizedRect(rectInSelection, selectionRect.width(), selectionRect.height())));
                }
            }

            QRect updatedRect = d->mouseSelectionRect.normalized().adjusted(0, 0, 1, 1);
            updatedRect.translate(-contentAreaPosition());
            d->mouseSelecting = false;
            d->mouseSelectionRect.setCoords(0, 0, 0, 0);
            d->tableSelectionCols.clear();
            d->tableSelectionRows.clear();
            guessTableDividers();
            viewport()->update(updatedRect);
        }

        if (!d->document->isAllowed(Okular::AllowCopy)) {
            d->messageWindow->display(i18n("Copy forbidden by DRM"), QString(), PageViewMessage::Info, -1);
            break;
        }

        QClipboard *cb = QApplication::clipboard();
        if (cb->supportsSelection()) {
            cb->setMimeData(getTableContents(), QClipboard::Selection);
        }

    } break;

    case Okular::Settings::EnumMouseMode::TextSelect:
        // if it is a left release checks if is over a previous link press
        if (leftButton && mouseReleaseOverLink(d->mouseOverLinkObject)) {
            selectionClear();
            break;
        }

        if (d->mouseTextSelecting) {
            d->mouseTextSelecting = false;
            //                    textSelectionClear();
            if (d->document->isAllowed(Okular::AllowCopy)) {
                const QString text = d->selectedText();
                if (!text.isEmpty()) {
                    QClipboard *cb = QApplication::clipboard();
                    if (cb->supportsSelection()) {
                        cb->setText(text, QClipboard::Selection);
                    }
                }
            }
        } else if (!d->mousePressPos.isNull() && rightButton) {
            PageViewItem *item = pickItemOnPoint(eventPos.x(), eventPos.y());
            // if there is text selected in the page
            if (item) {
                QAction *httpLink = nullptr;
                QAction *textToClipboard = nullptr;
                QAction *textWithoutLineBreaksToClipboard = nullptr;
                QString url;

                QMenu *menu = createProcessLinkMenu(item, eventPos);
                const bool mouseClickOverLink = (menu != nullptr);
#if HAVE_SPEECH
                const QAction *speakText = nullptr;
#endif
                if (item->page()->textSelection()) {
                    if (!menu) {
                        menu = new QMenu(this);
                    }
                    textToClipboard = menu->addAction(QIcon::fromTheme(QStringLiteral("edit-copy")), i18n("Copy Text"));
                    textWithoutLineBreaksToClipboard = menu->addAction(QIcon::fromTheme(QStringLiteral("edit-copy-without-line-breaks")), i18n("Copy Text (Without line breaks)"));

#if HAVE_SPEECH
                    if (Okular::Settings::useTTS()) {
                        speakText = menu->addAction(QIcon::fromTheme(QStringLiteral("text-speak")), i18n("Speak Text"));
                    }
#endif
                    if (!d->document->isAllowed(Okular::AllowCopy)) {
                        textToClipboard->setEnabled(false);
                        textToClipboard->setText(i18n("Copy forbidden by DRM"));
                        textWithoutLineBreaksToClipboard->setEnabled(false);
                        textWithoutLineBreaksToClipboard->setText(i18n("Copy forbidden by DRM"));
                    } else {
                        addSearchWithinDocumentAction(menu, d->selectedText());
                        addWebShortcutsMenu(menu, d->selectedText());
                        addAiTranslationActions(menu, d->selectedText());
                    }

                    // if the right-click was over a link add "Follow This link" instead of "Go to"
                    if (!mouseClickOverLink) {
                        url = UrlUtils::getUrl(d->selectedText());
                        if (!url.isEmpty()) {
                            const QString squeezedText = KStringHandler::rsqueeze(url, linkTextPreviewLength);
                            httpLink = menu->addAction(i18n("Go to '%1'", squeezedText));
                            httpLink->setObjectName(QStringLiteral("GoToAction"));
                        }
                    }
                }

                if (menu) {
                    menu->setObjectName(QStringLiteral("PopupMenu"));

                    const QAction *choice = menu->exec(e->globalPosition().toPoint());
                    // check if the user really selected an action
                    if (choice) {
                        if (choice == textToClipboard) {
                            copyTextSelection(TextCopyMode::AsProvided);
                        } else if (choice == textWithoutLineBreaksToClipboard) {
                            copyTextSelection(TextCopyMode::WithoutLineBreaks);
#if HAVE_SPEECH
                        } else if (choice == speakText) {
                            const QString text = d->selectedText();
                            d->tts()->say(text);
#endif
                        } else if (choice == httpLink) {
                            auto *job = new KIO::OpenUrlJob(QUrl(url));
                            job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, this));
                            job->start();
                        }
                    }

                    menu->deleteLater();
                }
            }
        }
        break;
    }

    // reset mouse press / 'drag start' position
    d->mousePressPos = QPointF();
}

void PageView::guessTableDividers()
{
    QList<QPair<double, int>> colTicks, rowTicks, colSelectionTicks, rowSelectionTicks;

    for (const TableSelectionPart &tsp : std::as_const(d->tableSelectionParts)) {
        // add ticks for the edges of this area...
        colSelectionTicks.append(qMakePair(tsp.rectInSelection.left, +1));
        colSelectionTicks.append(qMakePair(tsp.rectInSelection.right, -1));
        rowSelectionTicks.append(qMakePair(tsp.rectInSelection.top, +1));
        rowSelectionTicks.append(qMakePair(tsp.rectInSelection.bottom, -1));

        // get the words in this part
        Okular::RegularAreaRect rects;
        rects.append(tsp.rectInItem);
        const Okular::TextEntity::List words = tsp.item->page()->words(&rects, Okular::TextPage::CentralPixelTextAreaInclusionBehaviour);

        for (const Okular::TextEntity &te : words) {
            if (te.text().isEmpty()) {
                continue;
            }

            Okular::NormalizedRect wordArea = te.area();

            // convert it from item coordinates to part coordinates
            wordArea.left -= tsp.rectInItem.left;
            wordArea.left /= (tsp.rectInItem.right - tsp.rectInItem.left);
            wordArea.right -= tsp.rectInItem.left;
            wordArea.right /= (tsp.rectInItem.right - tsp.rectInItem.left);
            wordArea.top -= tsp.rectInItem.top;
            wordArea.top /= (tsp.rectInItem.bottom - tsp.rectInItem.top);
            wordArea.bottom -= tsp.rectInItem.top;
            wordArea.bottom /= (tsp.rectInItem.bottom - tsp.rectInItem.top);

            // convert from part coordinates to table coordinates
            wordArea.left *= (tsp.rectInSelection.right - tsp.rectInSelection.left);
            wordArea.left += tsp.rectInSelection.left;
            wordArea.right *= (tsp.rectInSelection.right - tsp.rectInSelection.left);
            wordArea.right += tsp.rectInSelection.left;
            wordArea.top *= (tsp.rectInSelection.bottom - tsp.rectInSelection.top);
            wordArea.top += tsp.rectInSelection.top;
            wordArea.bottom *= (tsp.rectInSelection.bottom - tsp.rectInSelection.top);
            wordArea.bottom += tsp.rectInSelection.top;

            // add to the ticks arrays...
            colTicks.append(qMakePair(wordArea.left, +1));
            colTicks.append(qMakePair(wordArea.right, -1));
            rowTicks.append(qMakePair(wordArea.top, +1));
            rowTicks.append(qMakePair(wordArea.bottom, -1));
        }
    }

    int tally = 0;

    std::sort(colSelectionTicks.begin(), colSelectionTicks.end());
    std::sort(rowSelectionTicks.begin(), rowSelectionTicks.end());

    for (int i = 0; i < colSelectionTicks.length(); ++i) {
        tally += colSelectionTicks[i].second;
        if (tally == 0 && i + 1 < colSelectionTicks.length() && colSelectionTicks[i + 1].first != colSelectionTicks[i].first) {
            colTicks.append(qMakePair(colSelectionTicks[i].first, +1));
            colTicks.append(qMakePair(colSelectionTicks[i + 1].first, -1));
        }
    }
    Q_ASSERT(tally == 0);

    for (int i = 0; i < rowSelectionTicks.length(); ++i) {
        tally += rowSelectionTicks[i].second;
        if (tally == 0 && i + 1 < rowSelectionTicks.length() && rowSelectionTicks[i + 1].first != rowSelectionTicks[i].first) {
            rowTicks.append(qMakePair(rowSelectionTicks[i].first, +1));
            rowTicks.append(qMakePair(rowSelectionTicks[i + 1].first, -1));
        }
    }
    Q_ASSERT(tally == 0);

    std::sort(colTicks.begin(), colTicks.end());
    std::sort(rowTicks.begin(), rowTicks.end());

    for (int i = 0; i < colTicks.length(); ++i) {
        tally += colTicks[i].second;
        if (tally == 0 && i + 1 < colTicks.length() && colTicks[i + 1].first != colTicks[i].first) {
            d->tableSelectionCols.append((colTicks[i].first + colTicks[i + 1].first) / 2);
            d->tableDividersGuessed = true;
        }
    }
    Q_ASSERT(tally == 0);

    for (int i = 0; i < rowTicks.length(); ++i) {
        tally += rowTicks[i].second;
        if (tally == 0 && i + 1 < rowTicks.length() && rowTicks[i + 1].first != rowTicks[i].first) {
            d->tableSelectionRows.append((rowTicks[i].first + rowTicks[i + 1].first) / 2);
            d->tableDividersGuessed = true;
        }
    }
    Q_ASSERT(tally == 0);
}

void PageView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        const QPoint eventPos = contentAreaPoint(e->pos());
        if (d->pdfEditMode) {
            PageViewItem *pageItem = nullptr;
            QPointF normalizedPoint;
            if (!pdfEditNormalizedPointAt(eventPos, &pageItem, &normalizedPoint)) {
                return;
            }

            const int itemId = d->pdfEditModel.itemAt(pageItem->pageNumber() + 1, normalizedPoint);
            if (itemId > 0) {
                d->pdfEditModel.selectItemOrGroup(itemId);
                updatePdfEditActions();
                viewport()->update();
                if (const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem(); selectedItem && selectedItem->canEditText()) {
                    editSelectedPdfEditText();
                }
            }
            return;
        }

        const PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
        if (pageItem) {
            if (d->pageOrganizerMode) {
                openPageOrganizerPageInView(pageItem->pageNumber() + 1);
                return;
            }

            // find out normalized mouse coords inside current item
            double nX = pageItem->absToPageX(eventPos.x());
            double nY = pageItem->absToPageY(eventPos.y());

            if (d->mouseMode == Okular::Settings::EnumMouseMode::TextSelect) {
                textSelectionClear();

                std::unique_ptr<Okular::RegularAreaRect> wordRect = pageItem->page()->wordAt(Okular::NormalizedPoint(nX, nY));
                if (wordRect) {
                    // TODO words with hyphens across pages
                    d->document->setPageTextSelection(pageItem->pageNumber(), std::move(wordRect), palette().color(QPalette::Active, QPalette::Highlight));
                    d->pagesWithTextSelection << pageItem->pageNumber();
                    if (d->document->isAllowed(Okular::AllowCopy)) {
                        const QString text = d->selectedText();
                        if (!text.isEmpty()) {
                            QClipboard *cb = QApplication::clipboard();
                            if (cb->supportsSelection()) {
                                cb->setText(text, QClipboard::Selection);
                            }
                        }
                    }
                    return;
                }
            }

            const QRect &itemRect = pageItem->uncroppedGeometry();
            Okular::Annotation *ann = nullptr;

            const Okular::ObjectRect *orect = pageItem->page()->objectRect(Okular::ObjectRect::OAnnotation, nX, nY, itemRect.width(), itemRect.height());
            if (orect) {
                ann = static_cast<const Okular::AnnotationObjectRect *>(orect)->annotation();
            }
            if (ann && ann->subType() != Okular::Annotation::AWidget) {
                openAnnotationWindow(ann, pageItem->pageNumber());
            }
        }
    }
}

void PageView::wheelEvent(QWheelEvent *e)
{
    if (!d->document->isOpened()) {
        QAbstractScrollArea::wheelEvent(e);
        return;
    }

    int delta = e->angleDelta().y(), vScroll = verticalScrollBar()->value();
    e->accept();

    if ((e->modifiers() & Qt::ControlModifier) == Qt::ControlModifier) {
        // Ctrl key is pressed, perform zoom instead of scroll

        // If left click is pressed while doing Ctrl+Wheel, we must temporarily fake a release else
        // QScroller will ignore scrollTo calls which are are required to properly center
        // the view on the mouse pointer instead of the middle of the viewport.
        bool isDragging = d->scroller->state() == QScroller::Pressed || d->scroller->state() == QScroller::Dragging;

        if (isDragging) {
            d->scroller->handleInput(QScroller::InputRelease, e->position(), e->timestamp() - 1);
        }

        float newZoom = d->zoomFactor * (1.0 + (delta / 500.0));
        zoomWithFixedCenter(ZoomRefreshCurrent, e->position(), newZoom);

        if (isDragging) {
            d->scroller->handleInput(QScroller::InputPress, e->position(), e->timestamp());
        }

        // remainingScroll is tracking the distance between where we wanted to zoom in and the real center.
        // This error can exist because of trying to zoom out near the border of a page.
        // With Ctrl + wheel, there is no start or end of zooming, so always reset remaningScroll.
        d->remainingScroll = QPointF(0.0, 0.0);
        return;
    }

    // Perform scroll
    if (!getContinuousMode() && vScroll == verticalScrollBar()->maximum() && delta < 0) {
        d->singlePageWheelAccumulatedDelta += delta;
        // go to next page
        if (d->singlePageWheelAccumulatedDelta <= -QWheelEvent::DefaultDeltasPerStep) {
            d->singlePageWheelAccumulatedDelta = 0;
            if ((int)d->document->currentPage() < d->items.count() - 1) {
                // more optimized than document->setNextPage and then move view to top
                Okular::DocumentViewport newViewport = d->document->viewport();
                newViewport.pageNumber += viewColumns();
                if (newViewport.pageNumber >= (int)d->items.count()) {
                    newViewport.pageNumber = d->items.count() - 1;
                }
                newViewport.rePos.enabled = true;
                newViewport.rePos.normalizedY = 0.0;
                d->document->setViewport(newViewport);
                d->scroller->scrollTo(QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value()), 0); // sync scroller with scrollbar
            }
        }
    } else if (!getContinuousMode() && vScroll == verticalScrollBar()->minimum() && delta > 0) {
        d->singlePageWheelAccumulatedDelta += delta;
        // go to prev page
        if (d->singlePageWheelAccumulatedDelta >= QWheelEvent::DefaultDeltasPerStep) {
            d->singlePageWheelAccumulatedDelta = 0;
            if (d->document->currentPage() > 0) {
                // more optimized than document->setPrevPage and then move view to bottom
                Okular::DocumentViewport newViewport = d->document->viewport();
                newViewport.pageNumber -= viewColumns();
                if (newViewport.pageNumber < 0) {
                    newViewport.pageNumber = 0;
                }
                newViewport.rePos.enabled = true;
                newViewport.rePos.normalizedY = 1.0;
                d->document->setViewport(newViewport);
                d->scroller->scrollTo(QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value()), 0); // sync scroller with scrollbar
            }
        }
    } else {
        d->singlePageWheelAccumulatedDelta = 0;
        // When the shift key is held down, scroll ten times faster
        int multiplier = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;

        if (delta != 0 && delta % QWheelEvent::DefaultDeltasPerStep == 0) {
            // number of scroll wheel steps Qt gives to us at the same time
            int count = abs(delta / QWheelEvent::DefaultDeltasPerStep) * multiplier;
            if (delta < 0) {
                slotScrollDown(count);
            } else {
                slotScrollUp(count);
            }
        } else {
            d->scroller->scrollTo(d->scroller->finalPosition() - e->angleDelta() * multiplier, 0);
        }
    }
}

bool PageView::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::ToolTip
        // Show tool tips only for those modes that change the cursor
        // to a hand when hovering over the link.
        && (d->mouseMode == Okular::Settings::EnumMouseMode::Browse || d->mouseMode == Okular::Settings::EnumMouseMode::RectSelect || d->mouseMode == Okular::Settings::EnumMouseMode::TextSelect ||
            d->mouseMode == Okular::Settings::EnumMouseMode::TrimSelect)) {
        QHelpEvent *he = static_cast<QHelpEvent *>(e);
        if (d->mouseAnnotation->isMouseOver()) {
            d->mouseAnnotation->routeTooltipEvent(he);
        } else {
            const QPoint eventPos = contentAreaPoint(he->pos());
            const PageViewItem *pageItem = pickItemOnPoint(eventPos.x(), eventPos.y());
            const Okular::ObjectRect *rect = nullptr;
            const Okular::Action *link = nullptr;
            if (pageItem) {
                double nX = pageItem->absToPageX(eventPos.x());
                double nY = pageItem->absToPageY(eventPos.y());
                rect = pageItem->page()->objectRect(Okular::ObjectRect::Action, nX, nY, pageItem->uncroppedWidth(), pageItem->uncroppedHeight());
                if (rect) {
                    link = static_cast<const Okular::Action *>(rect->object());
                }
            }

            if (link) {
                QRect r = rect->boundingRect(pageItem->uncroppedWidth(), pageItem->uncroppedHeight());
                r.translate(pageItem->uncroppedGeometry().topLeft());
                r.translate(-contentAreaPosition());
                QString tip = link->actionTip();
                if (!tip.isEmpty()) {
                    QToolTip::showText(he->globalPos(), tip, viewport(), r);
                }
            }
        }
        e->accept();
        return true;
    } else {
        // do not stop the event
        return QAbstractScrollArea::viewportEvent(e);
    }
}

void PageView::scrollContentsBy(int dx, int dy)
{
    // `viewport()->scroll(dx, dy, r)` bitblts the pixels — including the painted
    // copies of any floating child widgets (PDF-edit panel, inline text editor).
    // Those widgets do NOT actually move, so without invalidating their geometry
    // explicitly the scrolled pixel copies remain as ghosts. Collect them first
    // and force a repaint after the scroll.
    QRegion floatingRegion;
    auto noteFloating = [&floatingRegion](QWidget *w) {
        if (w && w->isVisible()) {
            floatingRegion += w->geometry();
        }
    };
    if (d->pdfEditMode) {
        noteFloating(d->pdfEditInlineTextEdit);
        noteFloating(d->pdfEditTextFormatPanel);
        noteFloating(d->pdfEditTextFormatPanelToggleButton);
        noteFloating(d->pdfEditPendingPanel);
        noteFloating(d->pdfEditDiagnosticsPanel);
    }

    const QRect r = viewport()->rect();
    viewport()->scroll(dx, dy, r);
    // HACK manually repaint the damaged regions, as it seems some updates are missed
    // thus leaving artifacts around
    QRegion rgn(r);
    rgn -= rgn & r.translated(dx, dy);

    for (const QRect &rect : rgn) {
        viewport()->update(rect);
    }

    if (d->pdfEditMode) {
        // The overlay selection/bounds are painted as part of the scrolled PDF
        // contents, but the live text editor and the format panels are real child
        // widgets of the viewport.  Recompute their viewport-relative geometry
        // after every scroll step; otherwise the selection rectangle moves while
        // the QTextEdit used for typing stays at its old screen position.
        updatePdfEditFloatingWidgets();
    }

    if (!floatingRegion.isEmpty()) {
        // Erase ghost copies of the floating widgets at their pre-scroll position,
        // the bitblt-translated position, and the newly recomputed widget bounds.
        viewport()->update(floatingRegion);
        viewport()->update(floatingRegion.translated(dx, dy));
        auto updateCurrentFloating = [this](QWidget *w) {
            if (w && w->isVisible()) {
                viewport()->update(w->geometry());
            }
        };
        updateCurrentFloating(d->pdfEditInlineTextEdit);
        updateCurrentFloating(d->pdfEditTextFormatPanel);
        updateCurrentFloating(d->pdfEditTextFormatPanelToggleButton);
        updateCurrentFloating(d->pdfEditPendingPanel);
        updateCurrentFloating(d->pdfEditDiagnosticsPanel);
    }

    updateCursor();
}
// END widget events

std::vector<std::unique_ptr<Okular::RegularAreaRect>> PageView::textSelections(const QPoint start, const QPoint end, int &firstpage)
{
    firstpage = -1;
    std::vector<std::unique_ptr<Okular::RegularAreaRect>> ret;
    QSet<int> affectedItemsSet;
    QRect selectionRect = QRect::span(start, end);
    for (const PageViewItem *item : std::as_const(d->items)) {
        if (item->isVisible() && selectionRect.intersects(item->croppedGeometry())) {
            affectedItemsSet.insert(item->pageNumber());
        }
    }
#ifdef PAGEVIEW_DEBUG
    qCDebug(OkularUiDebug) << ">>>> item selected by mouse:" << affectedItemsSet.count();
#endif

    if (!affectedItemsSet.isEmpty()) {
        // is the mouse drag line the ne-sw diagonal of the selection rect?
        bool direction_ne_sw = start == selectionRect.topRight() || start == selectionRect.bottomLeft();

        int tmpmin = d->document->pages();
        int tmpmax = 0;
        for (const int p : std::as_const(affectedItemsSet)) {
            if (p < tmpmin) {
                tmpmin = p;
            }
            if (p > tmpmax) {
                tmpmax = p;
            }
        }

        const PageViewItem *a = pickItemOnPoint((int)(direction_ne_sw ? selectionRect.right() : selectionRect.left()), (int)selectionRect.top());
        int min = a && (a->pageNumber() != tmpmax) ? a->pageNumber() : tmpmin;
        const PageViewItem *b = pickItemOnPoint((int)(direction_ne_sw ? selectionRect.left() : selectionRect.right()), (int)selectionRect.bottom());
        int max = b && (b->pageNumber() != tmpmin) ? b->pageNumber() : tmpmax;

        QList<int> affectedItemsIds;
        for (int i = min; i <= max; ++i) {
            affectedItemsIds.append(i);
        }
#ifdef PAGEVIEW_DEBUG
        qCDebug(OkularUiDebug) << ">>>> pages:" << affectedItemsIds;
#endif
        firstpage = affectedItemsIds.first();

        if (affectedItemsIds.count() == 1) {
            const PageViewItem *item = d->items[affectedItemsIds.first()];
            selectionRect.translate(-item->uncroppedGeometry().topLeft());
            ret.push_back(textSelectionForItem(item, direction_ne_sw ? selectionRect.topRight() : selectionRect.topLeft(), direction_ne_sw ? selectionRect.bottomLeft() : selectionRect.bottomRight()));
        } else if (affectedItemsIds.count() > 1) {
            // first item
            const PageViewItem *first = d->items[affectedItemsIds.first()];
            QRect geom = first->croppedGeometry().intersected(selectionRect).translated(-first->uncroppedGeometry().topLeft());
            ret.push_back(textSelectionForItem(first, selectionRect.bottom() > geom.height() ? (direction_ne_sw ? geom.topRight() : geom.topLeft()) : (direction_ne_sw ? geom.bottomRight() : geom.bottomLeft()), QPoint()));
            // last item
            const PageViewItem *last = d->items[affectedItemsIds.last()];
            geom = last->croppedGeometry().intersected(selectionRect).translated(-last->uncroppedGeometry().topLeft());
            // the last item needs to appended at last...
            std::unique_ptr<Okular::RegularAreaRect> lastArea =
                textSelectionForItem(last, QPoint(), selectionRect.bottom() > geom.height() ? (direction_ne_sw ? geom.bottomLeft() : geom.bottomRight()) : (direction_ne_sw ? geom.topLeft() : geom.topRight()));
            affectedItemsIds.removeFirst();
            affectedItemsIds.removeLast();
            // item between the two above
            for (const int page : std::as_const(affectedItemsIds)) {
                ret.push_back(textSelectionForItem(d->items[page]));
            }
            ret.push_back(std::move(lastArea));
        }
    }
    return ret;
}

const QRect &PageView::viewportBoundsForAnnotationWindows()
{
    return viewport()->geometry();
}

void PageView::notifyAnnotationWindowsAboutViewportBoundsChange()
{
    const auto bounds = viewportBoundsForAnnotationWindows();
    for (const auto &aw : std::as_const(d->m_annowindows)) {
        aw->updateViewportBounds(bounds);
    }
}

void PageView::drawDocumentOnPainter(const QRect contentsRect, QPainter *p)
{
    QColor backColor;

    if (d->pageOrganizerMode) {
        backColor = QColor(70, 70, 70);
    } else if (Okular::Settings::useCustomBackgroundColor()) {
        backColor = Okular::Settings::backgroundColor();
    } else {
        backColor = viewport()->palette().color(QPalette::Dark);
    }

    // create a region from which we'll subtract painted rects
    QRegion remainingArea(contentsRect);

    // This loop draws the actual pages
    // iterate over all items painting the ones intersecting contentsRect
    for (const PageViewItem *item : std::as_const(d->items)) {
        // check if a piece of the page intersects the contents rect
        if (!item->isVisible() || !item->croppedGeometry().intersects(contentsRect)) {
            continue;
        }

        // get item and item's outline geometries
        const QRect itemGeometry = item->croppedGeometry();

        // move the painter to the top-left corner of the real page
        p->save();
        p->translate(itemGeometry.left(), itemGeometry.top());

        // draw the page using the PagePainter with all flags active
        if (contentsRect.intersects(itemGeometry)) {
            Okular::NormalizedPoint *viewPortPoint = nullptr;
            Okular::NormalizedPoint point(d->lastSourceLocationViewportNormalizedX, d->lastSourceLocationViewportNormalizedY);
            if (Okular::Settings::showSourceLocationsGraphically() && item->pageNumber() == d->lastSourceLocationViewportPageNumber) {
                viewPortPoint = &point;
            }
            const QRect pixmapRect = contentsRect.intersected(itemGeometry).translated(-item->croppedGeometry().topLeft());
            PagePainter::paintCroppedPageOnPainter(p, item->page(), this, pageflags, item->uncroppedWidth(), item->uncroppedHeight(), pixmapRect, item->crop(), viewPortPoint);
        }

        // remove painted area from 'remainingArea' and restore painter
        remainingArea -= itemGeometry;
        p->restore();
    }

    // fill the visible area around the page with the background color
    for (const QRect &backRect : remainingArea) {
        p->fillRect(backRect, backColor);
    }

    // take outline and shadow into account when testing whether a repaint is necessary
    const qreal dpr = devicePixelRatioF();
    const QRect checkRect = contentsRect.adjusted(-3, -3, 1, 1);

    // Method to linearly interpolate between black (=(0,0,0), omitted) and the background color
    auto interpolateColor = [&backColor](double t) { return QColor(t * backColor.red(), t * backColor.green(), t * backColor.blue()); };

    // width of the shadow in device pixels
    static const int shadowWidth = 2 * dpr;

    // iterate over all items painting a black outline and a simple bottom/right gradient
    for (const PageViewItem *item : std::as_const(d->items)) {
        // check if a piece of the page intersects the contents rect
        if (!item->isVisible() || !item->croppedGeometry().intersects(checkRect)) {
            continue;
        }

        // get item and item's outline geometries
        const QRect itemGeometry = item->croppedGeometry();

        // move the painter to the top-left corner of the real page
        p->save();
        p->translate(itemGeometry.left(), itemGeometry.top());

        // draw the page outline (black border and bottom-right shadow)
        if (!itemGeometry.contains(contentsRect)) {
            const int itemWidth = itemGeometry.width();
            const int itemHeight = itemGeometry.height();
            // draw simple outline
            QPen pen(Qt::black);
            pen.setWidth(0);
            p->setPen(pen);

            const QRectF outline(-1.0 / dpr, -1.0 / dpr, itemWidth + 1.0 / dpr, itemHeight + 1.0 / dpr);
            p->drawRect(outline);

            // draw bottom/right gradient
            for (int i = 1; i <= shadowWidth; i++) {
                pen.setColor(interpolateColor(double(i) / (shadowWidth + 1)));
                p->setPen(pen);
                const QPointF left((i - 1) / dpr, itemHeight + i / dpr);
                const QPointF up(itemWidth + i / dpr, (i - 1) / dpr);
                const QPointF corner(itemWidth + i / dpr, itemHeight + i / dpr);
                p->drawLine(left, corner);
                p->drawLine(up, corner);
            }
        }

        p->restore();
    }

    if (d->pdfEditMode || !d->pdfEditModel.isEmpty()) {
        drawPdfEditOverlays(p, contentsRect);
    }

    if (d->pageOrganizerMode) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);

        QFont labelFont = p->font();
        labelFont.setPointSize(qMax(8, labelFont.pointSize()));
        p->setFont(labelFont);

        const QRect decorationCheckRect = contentsRect.adjusted(-48, -48, 48, 56);
        const QColor selectionFill(216, 239, 252, 210);
        const QColor selectionBorder(42, 146, 210);
        const QColor labelColor(238, 238, 238);
        const QColor selectedLabelColor(42, 88, 120);

        for (const PageViewItem *item : std::as_const(d->items)) {
            if (!item->isVisible() || !item->croppedGeometry().intersects(decorationCheckRect)) {
                continue;
            }

            const QRect itemGeometry = item->croppedGeometry();
            const QRect cardRect = pageOrganizerCardRect(item);
            const QRect labelRect(itemGeometry.left() - 28, itemGeometry.bottom() + 8, itemGeometry.width() + 56, 22);
            const int pageNumber = item->pageNumber() + 1;
            const bool selected = d->pageOrganizerSelectedPages.contains(pageNumber);

            if (selected) {
                p->fillRect(QRect(cardRect.left(), cardRect.top(), cardRect.width(), itemGeometry.top() - cardRect.top()), selectionFill);
                p->fillRect(QRect(cardRect.left(), itemGeometry.top(), itemGeometry.left() - cardRect.left(), itemGeometry.height()), selectionFill);
                p->fillRect(QRect(itemGeometry.right() + 1, itemGeometry.top(), cardRect.right() - itemGeometry.right(), itemGeometry.height()), selectionFill);
                p->fillRect(QRect(cardRect.left(), itemGeometry.bottom() + 1, cardRect.width(), cardRect.bottom() - itemGeometry.bottom()), selectionFill);
                QPen selectionPen(selectionBorder);
                selectionPen.setWidth(2);
                p->setPen(selectionPen);
                p->setBrush(Qt::NoBrush);
                p->drawRect(cardRect.adjusted(0, 0, -1, -1));
                p->setPen(selectedLabelColor);
            } else {
                p->setPen(labelColor);
            }

            p->drawText(labelRect, Qt::AlignHCenter | Qt::AlignVCenter, QString::number(pageNumber));
        }

        if (d->pageOrganizerDropTargetPage > 0 && !d->pageOrganizerSelectedPages.contains(d->pageOrganizerDropTargetPage)) {
            const PageViewItem *targetItem = d->items.value(d->pageOrganizerDropTargetPage - 1, nullptr);
            if (targetItem && targetItem->isVisible()) {
                const QRect itemGeometry = targetItem->croppedGeometry();
                const int indicatorX = itemGeometry.right() + 34;
                const int top = itemGeometry.top() - 18;
                const int bottom = itemGeometry.bottom() + 34;
                QPen indicatorPen(selectionBorder);
                indicatorPen.setWidth(3);
                p->setPen(indicatorPen);
                p->drawLine(QPoint(indicatorX, top), QPoint(indicatorX, bottom));

                const QString countLabel = pageOrganizerSelectionLabel(selectedPageOrganizerPages());
                const QRect labelRect(indicatorX - 46, top - 18, 92, 18);
                p->fillRect(labelRect, selectionFill);
                p->setPen(selectionBorder);
                p->drawRect(labelRect.adjusted(0, 0, -1, -1));
                p->setPen(selectedLabelColor);
                p->drawText(labelRect, Qt::AlignCenter, countLabel);
            }
        }

        p->restore();
    }
}

void PageView::updateItemSize(PageViewItem *item, int colWidth, int rowHeight)
{
    const Okular::Page *okularPage = item->page();
    double width = okularPage->width(), height = okularPage->height(), zoom = d->zoomFactor;
    Okular::NormalizedRect crop(0., 0., 1., 1.);

    // Handle cropping, due to either "Trim Margin" or "Trim to Selection" cases
    if ((Okular::Settings::trimMargins() && okularPage->isBoundingBoxKnown() && !okularPage->boundingBox().isNull()) || (d->aTrimToSelection && d->aTrimToSelection->isChecked() && !d->trimBoundingBox.isNull())) {
        crop = Okular::Settings::trimMargins() ? okularPage->boundingBox() : d->trimBoundingBox;

        // Rotate the bounding box
        for (int i = okularPage->rotation(); i > 0; --i) {
            Okular::NormalizedRect rot = crop;
            crop.left = 1 - rot.bottom;
            crop.top = rot.left;
            crop.right = 1 - rot.top;
            crop.bottom = rot.right;
        }

        // Expand the crop slightly beyond the bounding box (for Trim Margins only)
        if (Okular::Settings::trimMargins()) {
            static const double cropExpandRatio = 0.04;
            const double cropExpand = cropExpandRatio * ((crop.right - crop.left) + (crop.bottom - crop.top)) / 2;
            crop = Okular::NormalizedRect(crop.left - cropExpand, crop.top - cropExpand, crop.right + cropExpand, crop.bottom + cropExpand) & Okular::NormalizedRect(0, 0, 1, 1);
        }

        // We currently generate a larger image and then crop it, so if the
        // crop rect is very small the generated image is huge. Hence, we shouldn't
        // let the crop rect become too small.
        static double minCropRatio;
        if (Okular::Settings::trimMargins()) {
            // Make sure we crop by at most 50% in either dimension:
            minCropRatio = 0.5;
        } else {
            // Looser Constraint for "Trim Selection"
            minCropRatio = 0.20;
        }
        if ((crop.right - crop.left) < minCropRatio) {
            const double newLeft = (crop.left + crop.right) / 2 - minCropRatio / 2;
            crop.left = qMax(0.0, qMin(1.0 - minCropRatio, newLeft));
            crop.right = crop.left + minCropRatio;
        }
        if ((crop.bottom - crop.top) < minCropRatio) {
            const double newTop = (crop.top + crop.bottom) / 2 - minCropRatio / 2;
            crop.top = qMax(0.0, qMin(1.0 - minCropRatio, newTop));
            crop.bottom = crop.top + minCropRatio;
        }

        width *= (crop.right - crop.left);
        height *= (crop.bottom - crop.top);
#ifdef PAGEVIEW_DEBUG
        qCDebug(OkularUiDebug) << "Cropped page" << okularPage->number() << "to" << crop << "width" << width << "height" << height << "by bbox" << okularPage->boundingBox();
#endif
    }

    if (d->pageOrganizerMode) {
        const double scaleW = colWidth > 0 ? (double)colWidth / width : d->zoomFactor;
        const double scaleH = rowHeight > 0 ? (double)rowHeight / height : d->zoomFactor;
        zoom = qMin(d->zoomFactor, qMin(scaleW, scaleH));
        item->setWHZC((int)(zoom * width), (int)(zoom * height), zoom, crop);
        return;
    }

    if (d->zoomMode == ZoomFixed) {
        width *= zoom;
        height *= zoom;
        item->setWHZC((int)width, (int)height, d->zoomFactor, crop);
    } else if (d->zoomMode == ZoomFitWidth) {
        height = (height / width) * colWidth;
        zoom = (double)colWidth / width;
        item->setWHZC(colWidth, (int)height, zoom, crop);
        if ((uint)item->pageNumber() == d->document->currentPage()) {
            d->zoomFactor = zoom;
        }
    } else if (d->zoomMode == ZoomFitPage) {
        const double scaleW = (double)colWidth / (double)width;
        const double scaleH = (double)rowHeight / (double)height;
        zoom = qMin(scaleW, scaleH);
        item->setWHZC((int)(zoom * width), (int)(zoom * height), zoom, crop);
        if ((uint)item->pageNumber() == d->document->currentPage()) {
            d->zoomFactor = zoom;
        }
    } else if (d->zoomMode == ZoomFitAuto) {
        const double aspectRatioRelation = 1.25; // relation between aspect ratios for "auto fit"
        const double uiAspect = (double)rowHeight / (double)colWidth;
        const double pageAspect = (double)height / (double)width;
        const double rel = uiAspect / pageAspect;

        if (!getContinuousMode() && rel > aspectRatioRelation) {
            // UI space is relatively much higher than the page
            zoom = (double)rowHeight / (double)height;
        } else if (rel < 1.0 / aspectRatioRelation) {
            // UI space is relatively much wider than the page in relation
            zoom = (double)colWidth / (double)width;
        } else {
            // aspect ratios of page and UI space are very similar
            const double scaleW = (double)colWidth / (double)width;
            const double scaleH = (double)rowHeight / (double)height;
            zoom = qMin(scaleW, scaleH);
        }
        item->setWHZC((int)(zoom * width), (int)(zoom * height), zoom, crop);
        if ((uint)item->pageNumber() == d->document->currentPage()) {
            d->zoomFactor = zoom;
        }
    }
#ifndef NDEBUG
    else {
        qCDebug(OkularUiDebug) << "calling updateItemSize with unrecognized d->zoomMode!";
    }
#endif
}

PageViewItem *PageView::pickItemOnPoint(int x, int y)
{
    PageViewItem *item = nullptr;
    for (PageViewItem *i : std::as_const(d->visibleItems)) {
        const QRect &r = i->croppedGeometry();
        if (x < r.right() && x > r.left() && y < r.bottom()) {
            if (y > r.top()) {
                item = i;
            }
            break;
        }
    }
    return item;
}

void PageView::textSelectionClear()
{
    // something to clear
    if (!d->pagesWithTextSelection.isEmpty()) {
        for (const int page : std::as_const(d->pagesWithTextSelection)) {
            d->document->setPageTextSelection(page, nullptr, QColor());
        }
        d->pagesWithTextSelection.clear();
    }
}

void PageView::selectionStart(const QPoint pos, const QColor &color, bool /*aboveAll*/)
{
    selectionClear();
    d->mouseSelecting = true;
    d->mouseSelectionRect.setRect(pos.x(), pos.y(), 1, 1);
    d->mouseSelectionColor = color;
    // ensures page doesn't scroll
    if (d->autoScrollTimer) {
        d->scrollIncrement = 0;
        d->autoScrollTimer->stop();
    }
}

void PageView::scrollPosIntoView(const QPoint pos)
{
    // this number slows the speed of the page by its value, chosen not to be too fast or too slow, the actual speed is determined from the mouse position, not critical
    const int damping = 6;

    if (pos.x() < horizontalScrollBar()->value()) {
        d->dragScrollVector.setX((pos.x() - horizontalScrollBar()->value()) / damping);
    } else if (horizontalScrollBar()->value() + viewport()->width() < pos.x()) {
        d->dragScrollVector.setX((pos.x() - horizontalScrollBar()->value() - viewport()->width()) / damping);
    } else {
        d->dragScrollVector.setX(0);
    }

    if (pos.y() < verticalScrollBar()->value()) {
        d->dragScrollVector.setY((pos.y() - verticalScrollBar()->value()) / damping);
    } else if (verticalScrollBar()->value() + viewport()->height() < pos.y()) {
        d->dragScrollVector.setY((pos.y() - verticalScrollBar()->value() - viewport()->height()) / damping);
    } else {
        d->dragScrollVector.setY(0);
    }

    if (d->dragScrollVector != QPoint(0, 0)) {
        if (!d->dragScrollTimer.isActive()) {
            d->dragScrollTimer.start(1000 / 60); // 60 fps
        }
    } else {
        d->dragScrollTimer.stop();
    }
}

QPoint PageView::viewportToContentArea(const Okular::DocumentViewport &vp) const
{
    Q_ASSERT(vp.pageNumber >= 0);

    const QRect &r = d->items[vp.pageNumber]->croppedGeometry();
    QPoint c {r.left(), r.top()};

    if (vp.rePos.enabled) {
        // Convert the coordinates of vp to normalized coordinates on the cropped page.
        // This is a no-op if the page isn't cropped.
        const Okular::NormalizedRect &crop = d->items[vp.pageNumber]->crop();
        const double normalized_on_crop_x = (vp.rePos.normalizedX - crop.left) / (crop.right - crop.left);
        const double normalized_on_crop_y = (vp.rePos.normalizedY - crop.top) / (crop.bottom - crop.top);

        if (vp.rePos.pos == Okular::DocumentViewport::Center) {
            c.rx() += qRound(normClamp(normalized_on_crop_x, 0.5) * (double)r.width());
            c.ry() += qRound(normClamp(normalized_on_crop_y, 0.0) * (double)r.height());
        } else {
            // TopLeft
            c.rx() += qRound(normClamp(normalized_on_crop_x, 0.0) * (double)r.width() + viewport()->width() / 2.0);
            c.ry() += qRound(normClamp(normalized_on_crop_y, 0.0) * (double)r.height() + viewport()->height() / 2.0);
        }
    } else {
        // exact repositioning disabled, align page top margin with viewport top border by default
        c.rx() += r.width() / 2;
        c.ry() += viewport()->height() / 2 - 10;
    }
    return c;
}

void PageView::updateSelection(const QPoint pos)
{
    if (d->mouseSelecting) {
        scrollPosIntoView(pos);
        // update the selection rect
        QRect updateRect = d->mouseSelectionRect;
        d->mouseSelectionRect.setBottomLeft(pos);
        updateRect |= d->mouseSelectionRect;
        updateRect.translate(-contentAreaPosition());
        viewport()->update(updateRect.adjusted(-1, -2, 2, 1));
    } else if (d->mouseTextSelecting) {
        scrollPosIntoView(pos);
        int first = -1;
        std::vector<std::unique_ptr<Okular::RegularAreaRect>> selections = textSelections(pos, d->mouseSelectPos.toPoint(), first);
        QSet<int> pagesWithSelectionSet;
        for (size_t i = 0; i < selections.size(); ++i) {
            pagesWithSelectionSet.insert(i + first);
        }

        const QSet<int> noMoreSelectedPages = d->pagesWithTextSelection - pagesWithSelectionSet;
        // clear the selection from pages not selected anymore
        for (int p : noMoreSelectedPages) {
            d->document->setPageTextSelection(p, nullptr, QColor());
        }
        // set the new selection for the selected pages
        for (int p : std::as_const(pagesWithSelectionSet)) {
            d->document->setPageTextSelection(p, std::move(selections[p - first]), palette().color(QPalette::Active, QPalette::Highlight));
        }
        d->pagesWithTextSelection = pagesWithSelectionSet;
    }
}

static Okular::NormalizedPoint rotateInNormRect(const QPoint rotated, const QRect rect, Okular::Rotation rotation)
{
    Okular::NormalizedPoint ret;

    switch (rotation) {
    case Okular::Rotation0:
        ret = Okular::NormalizedPoint(rotated.x(), rotated.y(), rect.width(), rect.height());
        break;
    case Okular::Rotation90:
        ret = Okular::NormalizedPoint(rotated.y(), rect.width() - rotated.x(), rect.height(), rect.width());
        break;
    case Okular::Rotation180:
        ret = Okular::NormalizedPoint(rect.width() - rotated.x(), rect.height() - rotated.y(), rect.width(), rect.height());
        break;
    case Okular::Rotation270:
        ret = Okular::NormalizedPoint(rect.height() - rotated.y(), rotated.x(), rect.height(), rect.width());
        break;
    }

    return ret;
}

std::unique_ptr<Okular::RegularAreaRect> PageView::textSelectionForItem(const PageViewItem *item, const QPoint startPoint, const QPoint endPoint)
{
    const QRect &geometry = item->uncroppedGeometry();
    Okular::NormalizedPoint startCursor(0.0, 0.0);
    if (!startPoint.isNull()) {
        startCursor = rotateInNormRect(startPoint, geometry, item->page()->rotation());
    }
    Okular::NormalizedPoint endCursor(1.0, 1.0);
    if (!endPoint.isNull()) {
        endCursor = rotateInNormRect(endPoint, geometry, item->page()->rotation());
    }
    Okular::TextSelection mouseTextSelectionInfo(startCursor, endCursor);

    const Okular::Page *okularPage = item->page();

    if (!okularPage->hasTextPage()) {
        d->document->requestTextPage(okularPage->number());
    }

    std::unique_ptr<Okular::RegularAreaRect> selectionArea = okularPage->textArea(mouseTextSelectionInfo);
#ifdef PAGEVIEW_DEBUG
    qCDebug(OkularUiDebug).nospace() << "text areas (" << okularPage->number() << "): " << (selectionArea ? QString::number(selectionArea->count()) : QStringLiteral("(none)"));
#endif
    return selectionArea;
}

void PageView::selectionClear(const ClearMode mode)
{
    QRect updatedRect = d->mouseSelectionRect.normalized().adjusted(-2, -2, 2, 2);
    d->mouseSelecting = false;
    d->mouseSelectionRect.setCoords(0, 0, 0, 0);
    d->tableSelectionCols.clear();
    d->tableSelectionRows.clear();
    d->tableDividersGuessed = false;
    for (const TableSelectionPart &tsp : std::as_const(d->tableSelectionParts)) {
        QRect selectionPartRect = tsp.rectInItem.geometry(tsp.item->uncroppedWidth(), tsp.item->uncroppedHeight());
        selectionPartRect.translate(tsp.item->uncroppedGeometry().topLeft());
        // should check whether this is on-screen here?
        updatedRect = updatedRect.united(selectionPartRect);
    }
    if (mode != ClearOnlyDividers) {
        d->tableSelectionParts.clear();
    }
    d->tableSelectionParts.clear();
    updatedRect.translate(-contentAreaPosition());
    viewport()->update(updatedRect);
}

// const to be used for both zoomFactorFitMode function and slotRelayoutPages.
static const int kcolWidthMargin = 6;
static const int krowHeightMargin = 12;

double PageView::zoomFactorFitMode(ZoomMode mode)
{
    const int pageCount = d->items.count();
    if (pageCount == 0) {
        return 0;
    }
    const bool facingCentered = Okular::Settings::viewMode() == Okular::Settings::EnumViewMode::FacingFirstCentered || (Okular::Settings::viewMode() == Okular::Settings::EnumViewMode::Facing && pageCount == 1);
    const bool overrideCentering = facingCentered && pageCount < 3;
    const int nCols = overrideCentering ? 1 : viewColumns();
    const int colWidth = viewport()->width() / nCols - kcolWidthMargin;
    const double rowHeight = viewport()->height() - krowHeightMargin;
    const PageViewItem *currentItem = d->items[qMax(0, (int)d->document->currentPage())];
    // prevent segmentation fault when opening a new document;
    if (!currentItem) {
        return 0;
    }

    // We need the real width/height of the cropped page.
    const Okular::Page *okularPage = currentItem->page();
    const double width = okularPage->width() * currentItem->crop().width();
    const double height = okularPage->height() * currentItem->crop().height();

    if (mode == ZoomFitWidth) {
        return (double)colWidth / width;
    }
    if (mode == ZoomFitPage) {
        const double scaleW = (double)colWidth / (double)width;
        const double scaleH = (double)rowHeight / (double)height;
        return qMin(scaleW, scaleH);
    }
    return 0;
}

static double parseZoomString(QString z)
{
    // kdelibs4 sometimes adds accelerators to actions' text directly :(
    z.remove(QLatin1Char('&'));
    z.remove(QLatin1Char('%'));
    return QLocale().toDouble(z) / 100.0;
}

static QString makePrettyZoomString(double value)
{
    // we do not need to display 2-digit precision
    QString localValue(QLocale().toString(value * 100.0, 'f', 1));
    localValue.remove(QLocale().decimalPoint() + QLatin1Char('0'));
    // remove a trailing zero in numbers like 66.70
    if (localValue.right(1) == QLatin1String("0") && localValue.indexOf(QLocale().decimalPoint()) > -1) {
        localValue.chop(1);
    }
    return localValue;
}

void PageView::updateZoom(ZoomMode newZoomMode)
{
    if (newZoomMode == ZoomFixed) {
        if (d->aZoom->currentItem() == 0) {
            newZoomMode = ZoomFitWidth;
        } else if (d->aZoom->currentItem() == 1) {
            newZoomMode = ZoomFitPage;
        } else if (d->aZoom->currentItem() == 2) {
            newZoomMode = ZoomFitAuto;
        }
    }

    float newFactor = d->zoomFactor;
    const QAction *checkedZoomAction = nullptr;
    switch (newZoomMode) {
    case ZoomFixed: { // ZoomFixed case
        newFactor = parseZoomString(d->aZoom->currentText());
    } break;
    case ZoomIn:
    case ZoomOut: {
        const float zoomFactorFitWidth = zoomFactorFitMode(ZoomFitWidth);
        const float zoomFactorFitPage = zoomFactorFitMode(ZoomFitPage);

        QList<float> zoomValue(kZoomValues.size());

        std::copy(kZoomValues.begin(), kZoomValues.end(), zoomValue.begin());
        zoomValue.append(zoomFactorFitWidth);
        zoomValue.append(zoomFactorFitPage);
        std::sort(zoomValue.begin(), zoomValue.end());

        QList<float>::iterator i;
        if (newZoomMode == ZoomOut) {
            if (newFactor <= zoomValue.first()) {
                return;
            }
            i = std::lower_bound(zoomValue.begin(), zoomValue.end(), newFactor) - 1;
        } else {
            if (newFactor >= zoomValue.last()) {
                return;
            }
            i = std::upper_bound(zoomValue.begin(), zoomValue.end(), newFactor);
        }
        const float tmpFactor = *i;
        if (tmpFactor == zoomFactorFitWidth) {
            newZoomMode = ZoomFitWidth;
            checkedZoomAction = d->aZoomFitWidth;
        } else if (tmpFactor == zoomFactorFitPage) {
            newZoomMode = ZoomFitPage;
            checkedZoomAction = d->aZoomFitPage;
        } else {
            newFactor = tmpFactor;
            newZoomMode = ZoomFixed;
        }
    } break;
    case ZoomActual:
        newZoomMode = ZoomFixed;
        newFactor = 1.0;
        break;
    case ZoomFitWidth:
        checkedZoomAction = d->aZoomFitWidth;
        break;
    case ZoomFitPage:
        checkedZoomAction = d->aZoomFitPage;
        break;
    case ZoomFitAuto:
        checkedZoomAction = d->aZoomAutoFit;
        break;
    case ZoomRefreshCurrent:
        newZoomMode = ZoomFixed;
        d->zoomFactor = -1;
        break;
    }
    const float upperZoomLimit = d->document->supportsTiles() ? 100.0 : 4.0;
    if (newFactor > upperZoomLimit) {
        newFactor = upperZoomLimit;
    }
    if (newFactor < kZoomValues[0]) {
        newFactor = kZoomValues[0];
    }

    if (newZoomMode != d->zoomMode || (newZoomMode == ZoomFixed && newFactor != d->zoomFactor)) {
        // rebuild layout and update the whole viewport
        d->zoomMode = newZoomMode;
        d->zoomFactor = newFactor;
        // be sure to block updates to document's viewport
        bool prevState = d->blockViewport;
        d->blockViewport = true;
        slotRelayoutPages();
        d->blockViewport = prevState;
        // request pixmaps
        slotRequestVisiblePixmaps();
        // update zoom text
        updateZoomText();
        // update actions checked state
        if (d->aZoomFitWidth) {
            d->aZoomFitWidth->setChecked(checkedZoomAction == d->aZoomFitWidth);
            d->aZoomFitPage->setChecked(checkedZoomAction == d->aZoomFitPage);
            d->aZoomAutoFit->setChecked(checkedZoomAction == d->aZoomAutoFit);
        }
    } else if (newZoomMode == ZoomFixed && newFactor == d->zoomFactor) {
        updateZoomText();
    }

    updateZoomActionsEnabledStatus();
}

void PageView::updateZoomActionsEnabledStatus()
{
    const float upperZoomLimit = d->document->supportsTiles() ? kZoomValues.back() : 4.0;
    const bool hasPages = d->document && d->document->pages() > 0;

    if (d->aZoomFitWidth) {
        d->aZoomFitWidth->setEnabled(hasPages);
    }
    if (d->aZoomFitPage) {
        d->aZoomFitPage->setEnabled(hasPages);
    }
    if (d->aZoomAutoFit) {
        d->aZoomAutoFit->setEnabled(hasPages);
    }
    if (d->aZoom) {
        d->aZoom->selectableActionGroup()->setEnabled(hasPages);
        d->aZoom->setEnabled(hasPages);
    }
    if (d->aZoomIn) {
        d->aZoomIn->setEnabled(hasPages && d->zoomFactor < upperZoomLimit - 0.001);
    }
    if (d->aZoomOut) {
        d->aZoomOut->setEnabled(hasPages && d->zoomFactor > (kZoomValues[0] + 0.001));
    }
    if (d->aZoomActual) {
        d->aZoomActual->setEnabled(hasPages && d->zoomFactor != 1.0);
    }
}

void PageView::updateZoomText()
{
    // use current page zoom as zoomFactor if in ZoomFit/* mode
    if (d->zoomMode != ZoomFixed && d->items.count() > 0) {
        d->zoomFactor = d->items[qMax(0, (int)d->document->currentPage())]->zoomFactor();
    }
    float newFactor = d->zoomFactor;
    d->aZoom->removeAllActions();

    // add items that describe fit actions
    QStringList translated;
    translated << i18n("Fit Width") << i18n("Fit Page") << i18n("Auto Fit");

    // add percent items
    int idx = 0, selIdx = 3;
    bool inserted = false; // use: "d->zoomMode != ZoomFixed" to hide Fit/* zoom ratio
    int zoomValueCount = 11;
    if (d->document->supportsTiles()) {
        zoomValueCount = kZoomValues.size();
    }
    while (idx < zoomValueCount || !inserted) {
        float value = idx < zoomValueCount ? kZoomValues[idx] : newFactor;
        if (!inserted && newFactor < (value - 0.0001)) {
            value = newFactor;
        } else {
            idx++;
        }
        if (value > (newFactor - 0.0001) && value < (newFactor + 0.0001)) {
            inserted = true;
        }
        if (!inserted) {
            selIdx++;
        }
        const QString localizedValue = makePrettyZoomString(value);
        const QString i18nZoomName = i18nc("Zoom percentage value %1 will be replaced by the actual zoom factor value, so make sure you include it in your translation in order to not to break anything", "%1%", localizedValue);
        if (makePrettyZoomString(parseZoomString(i18nZoomName)) == localizedValue) {
            translated << i18nZoomName;
        } else {
            qWarning() << "Wrong translation of zoom percentage. Please file a bug";
            translated << QStringLiteral("%1%").arg(localizedValue);
        }
    }
    d->aZoom->setItems(translated);

    // select current item in list
    if (d->zoomMode == ZoomFitWidth) {
        selIdx = 0;
    } else if (d->zoomMode == ZoomFitPage) {
        selIdx = 1;
    } else if (d->zoomMode == ZoomFitAuto) {
        selIdx = 2;
    }
    // we have to temporarily enable the actions as otherwise we can't set a new current item
    d->aZoom->setEnabled(true);
    d->aZoom->selectableActionGroup()->setEnabled(true);
    d->aZoom->setCurrentItem(selIdx);
    d->aZoom->setEnabled(d->items.size() > 0);
    d->aZoom->selectableActionGroup()->setEnabled(d->items.size() > 0);
}

void PageView::updateViewMode(const int nr)
{
    const QList<QAction *> actions = d->viewModeActionGroup->actions();
    for (QAction *action : actions) {
        QVariant mode_id = action->data();
        if (mode_id.toInt() == nr) {
            action->trigger();
        }
    }
}

void PageView::updateCursor()
{
    const QPoint p = contentAreaPosition() + viewport()->mapFromGlobal(QCursor::pos());
    updateCursor(p);
}

void PageView::updateCursor(const QPoint p)
{
    // reset mouse over link it will be re-set if that still valid
    d->mouseOverLinkObject = nullptr;

    // detect the underlaying page (if present)
    const PageViewItem *pageItem = pickItemOnPoint(p.x(), p.y());
    QScroller::State scrollerState = d->scroller->state();

    if (d->pdfEditMode) {
        if (d->pdfEditDragging) {
            setCursor(cursorForPdfEditHandle(d->pdfEditDragHandle));
        } else if (pageItem && d->pdfEditTool == PdfEditTool::Select) {
            const QPointF normalizedPoint(qBound(0.0, pageItem->absToPageX(p.x()), 1.0), qBound(0.0, pageItem->absToPageY(p.y()), 1.0));
            const auto handle = static_cast<PdfEditHandle>(pdfEditHandleAt(pageItem, normalizedPoint));
            if (handle != PdfEditHandle::None) {
                setCursor(cursorForPdfEditHandle(handle));
            } else {
                setCursor(d->pdfEditModel.itemAt(pageItem->pageNumber() + 1, normalizedPoint) > 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
            }
        } else if (pageItem) {
            setCursor(Qt::CrossCursor);
        } else {
            setCursor(Qt::ArrowCursor);
        }
        d->mouseOnRect = false;
        return;
    }

    if (d->pageOrganizerMode) {
        if (d->pageOrganizerDragSourcePage > 0 && cursor().shape() == Qt::ClosedHandCursor) {
            setCursor(Qt::ClosedHandCursor);
        } else if (d->pageOrganizerMarqueeSelecting) {
            setCursor(Qt::ArrowCursor);
        } else if (pageItem) {
            setCursor(Qt::OpenHandCursor);
        } else {
            setCursor(Qt::ArrowCursor);
        }
        d->mouseOnRect = false;
        return;
    }

    if (d->annotator && d->annotator->active()) {
        if (pageItem || d->annotator->annotating()) {
            setCursor(d->annotator->cursor());
        } else {
            setCursor(Qt::ForbiddenCursor);
        }
    } else if (scrollerState == QScroller::Pressed || scrollerState == QScroller::Dragging) {
        setCursor(Qt::ClosedHandCursor);
    } else if (pageItem) {
        double nX = pageItem->absToPageX(p.x());
        double nY = pageItem->absToPageY(p.y());
        Qt::CursorShape cursorShapeFallback;

        // if over a ObjectRect (of type Link) change cursor to hand
        switch (d->mouseMode) {
        case Okular::Settings::EnumMouseMode::TextSelect:
            if (d->mouseTextSelecting) {
                setCursor(Qt::IBeamCursor);
                return;
            }
            cursorShapeFallback = Qt::IBeamCursor;
            break;
        case Okular::Settings::EnumMouseMode::Magnifier:
            setCursor(Qt::CrossCursor);
            return;
        case Okular::Settings::EnumMouseMode::RectSelect:
        case Okular::Settings::EnumMouseMode::TrimSelect:
            if (d->mouseSelecting) {
                setCursor(Qt::CrossCursor);
                return;
            }
            cursorShapeFallback = Qt::CrossCursor;
            break;
        case Okular::Settings::EnumMouseMode::Browse:
            d->mouseOnRect = false;
            if (d->mouseAnnotation->isMouseOver()) {
                d->mouseOnRect = true;
                setCursor(d->mouseAnnotation->cursor());
                return;
            } else {
                cursorShapeFallback = Qt::OpenHandCursor;
            }
            break;
        default:
            setCursor(Qt::ArrowCursor);
            return;
        }

        const Okular::ObjectRect *linkobj = pageItem->page()->objectRect(Okular::ObjectRect::Action, nX, nY, pageItem->uncroppedWidth(), pageItem->uncroppedHeight());
        if (linkobj) {
            d->mouseOverLinkObject = linkobj;
            d->mouseOnRect = true;
            setCursor(Qt::PointingHandCursor);
        } else {
            setCursor(cursorShapeFallback);
        }
    } else {
        // if there's no page over the cursor and we were showing the pointingHandCursor
        // go back to the normal one
        d->mouseOnRect = false;
        setCursor(Qt::ArrowCursor);
    }
}

void PageView::reloadForms()
{
    if (d->m_formsVisible) {
        for (PageViewItem *item : std::as_const(d->visibleItems)) {
            item->reloadFormWidgetsState();
        }
    }
}

void PageView::moveMagnifier(const QPoint p) // non scaled point
{
    const int w = d->magnifierView->width() * 0.5;
    const int h = d->magnifierView->height() * 0.5;

    int x = p.x() - w;
    int y = p.y() - h;

    const int max_x = viewport()->width();
    const int max_y = viewport()->height();

    QPoint scroll(0, 0);

    if (x < 0) {
        if (horizontalScrollBar()->value() > 0) {
            scroll.setX(x - w);
        }
        x = 0;
    }

    if (y < 0) {
        if (verticalScrollBar()->value() > 0) {
            scroll.setY(y - h);
        }
        y = 0;
    }

    if (p.x() + w > max_x) {
        if (horizontalScrollBar()->value() < horizontalScrollBar()->maximum()) {
            scroll.setX(p.x() + 2 * w - max_x);
        }
        x = max_x - d->magnifierView->width() - 1;
    }

    if (p.y() + h > max_y) {
        if (verticalScrollBar()->value() < verticalScrollBar()->maximum()) {
            scroll.setY(p.y() + 2 * h - max_y);
        }
        y = max_y - d->magnifierView->height() - 1;
    }

    if (!scroll.isNull()) {
        scrollPosIntoView(contentAreaPoint(p + scroll));
    }

    d->magnifierView->move(x, y);
}

void PageView::updateMagnifier(const QPoint p) // scaled point
{
    /* translate mouse coordinates to page coordinates and inform the magnifier of the situation */
    const PageViewItem *item = pickItemOnPoint(p.x(), p.y());
    if (item) {
        Okular::NormalizedPoint np(item->absToPageX(p.x()), item->absToPageY(p.y()));
        d->magnifierView->updateView(np, item->page());
    }
}

int PageView::viewColumns() const
{
    if (d->pageOrganizerMode) {
        constexpr int targetThumbnailCellWidth = 210;
        const int columnsThatFit = qMax(1, viewport()->width() / targetThumbnailCellWidth);
        return qMin(qMax(1, static_cast<int>(d->document->pages())), columnsThatFit);
    }

    int vm = Okular::Settings::viewMode();
    if (vm == Okular::Settings::EnumViewMode::Single) {
        return 1;
    } else if (vm == Okular::Settings::EnumViewMode::Facing || vm == Okular::Settings::EnumViewMode::FacingFirstCentered) {
        return 2;
    } else if (vm == Okular::Settings::EnumViewMode::Summary && d->document->pages() < Okular::Settings::viewColumns()) {
        return d->document->pages();
    } else {
        return Okular::Settings::viewColumns();
    }
}

void PageView::center(int cx, int cy, bool smoothMove)
{
    scrollTo(cx - viewport()->width() / 2, cy - viewport()->height() / 2, smoothMove);
}

void PageView::scrollTo(int x, int y, bool smoothMove)
{
    bool prevState = d->blockPixmapsRequest;

    int newValue = -1;
    if (x != horizontalScrollBar()->value() || y != verticalScrollBar()->value()) {
        newValue = 1; // Pretend this call is the result of a scrollbar event
    }

    d->blockPixmapsRequest = true;

    if (smoothMove) {
        d->scroller->scrollTo(QPoint(x, y), d->currentLongScrollDuration);
    } else {
        d->scroller->scrollTo(QPoint(x, y), 0);
    }

    d->blockPixmapsRequest = prevState;

    slotRequestVisiblePixmaps(newValue);
}

void PageView::toggleFormWidgets(bool on)
{
    bool somehadfocus = false;
    for (PageViewItem *item : std::as_const(d->items)) {
        const bool hadfocus = item->setFormWidgetsVisible(on);
        somehadfocus = somehadfocus || hadfocus;
    }
    if (somehadfocus) {
        setFocus();
    }
    d->m_formsVisible = on;
}

void PageView::resizeContentArea(const QSize newSize)
{
    const QSize vs = viewport()->size();
    int hRange = newSize.width() - vs.width();
    int vRange = newSize.height() - vs.height();
    if (horizontalScrollBar()->isVisible() && hRange == verticalScrollBar()->width() && verticalScrollBar()->isVisible() && vRange == horizontalScrollBar()->height() && Okular::Settings::showScrollBars()) {
        hRange = 0;
        vRange = 0;
    }
    horizontalScrollBar()->setRange(0, hRange);
    verticalScrollBar()->setRange(0, vRange);
    updatePageStep();
}

void PageView::updatePageStep()
{
    const QSize vs = viewport()->size();
    horizontalScrollBar()->setPageStep(vs.width());
    verticalScrollBar()->setPageStep(vs.height() * (100 - Okular::Settings::scrollOverlap()) / 100);
}

void PageView::addWebShortcutsMenu(QMenu *menu, const QString &text)
{
    if (text.isEmpty()) {
        return;
    }

    QString searchText = text;
    searchText = searchText.replace(QLatin1Char('\n'), QLatin1Char(' ')).replace(QLatin1Char('\r'), QLatin1Char(' ')).simplified();

    if (searchText.isEmpty()) {
        return;
    }

    KUriFilterData filterData(searchText);

    filterData.setSearchFilteringOptions(KUriFilterData::RetrievePreferredSearchProvidersOnly);

    if (KUriFilter::self()->filterSearchUri(filterData, KUriFilter::NormalTextFilter)) {
        const QStringList searchProviders = filterData.preferredSearchProviders();

        if (!searchProviders.isEmpty()) {
            QMenu *webShortcutsMenu = new QMenu(menu);
            webShortcutsMenu->setIcon(QIcon::fromTheme(QStringLiteral("preferences-web-browser-shortcuts")));

            const QString squeezedText = KStringHandler::rsqueeze(searchText, searchTextPreviewLength);
            webShortcutsMenu->setTitle(i18n("Search for '%1' with", squeezedText));

            QAction *action = nullptr;

            for (const QString &searchProvider : searchProviders) {
                action = new QAction(searchProvider, webShortcutsMenu);
                action->setIcon(QIcon::fromTheme(filterData.iconNameForPreferredSearchProvider(searchProvider)));
                action->setData(filterData.queryForPreferredSearchProvider(searchProvider));
                connect(action, &QAction::triggered, this, &PageView::slotHandleWebShortcutAction);
                webShortcutsMenu->addAction(action);
            }

            webShortcutsMenu->addSeparator();

            action = new QAction(i18n("Configure Web Shortcuts…"), webShortcutsMenu);
            action->setIcon(QIcon::fromTheme(QStringLiteral("configure")));
            connect(action, &QAction::triggered, this, &PageView::slotConfigureWebShortcuts);
            webShortcutsMenu->addAction(action);

            menu->addMenu(webShortcutsMenu);
        }
    }
}

void PageView::addAiTranslationActions(QMenu *menu, const QString &text)
{
    QString selectedText = text;
    selectedText.replace(QLatin1Char('\r'), QLatin1Char(' ')).replace(QLatin1Char('\n'), QLatin1Char(' '));
    selectedText = selectedText.simplified();
    if (selectedText.isEmpty()) {
        return;
    }

    menu->addSeparator();

    auto addTranslationAction = [this, menu, selectedText](const QString &provider, const QString &providerName, const QString &iconPath) {
        QAction *action = menu->addAction(QIcon(iconPath), i18n("Traduzir com %1", providerName));
        action->setObjectName(QStringLiteral("TranslateWith%1").arg(providerName));
        connect(action, &QAction::triggered, this, [this, provider, providerName, selectedText] {
            launchAiTranslation(provider, providerName, selectedText);
        });
    };

    addTranslationAction(QStringLiteral("chatgpt"), QStringLiteral("ChatGPT"), QStringLiteral(":/okular-ai-translation/icons/chatgpt.svg"));
    addTranslationAction(QStringLiteral("claude"), QStringLiteral("Claude"), QStringLiteral(":/okular-ai-translation/icons/claude.svg"));
    addTranslationAction(QStringLiteral("gemini"), QStringLiteral("Gemini"), QStringLiteral(":/okular-ai-translation/icons/gemini.svg"));
}

void PageView::setupAiChatActions(KActionCollection *ac)
{
    auto addChatAction = [this, ac](const QString &actionName, const QString &providerId, const QString &providerName, const QString &iconPath) {
        const QIcon icon = iconPath.startsWith(QLatin1Char(':')) ? QIcon(iconPath) : QIcon::fromTheme(iconPath);
        const bool localOnly = providerId == QLatin1String("local");
        const bool plannedOnly = providerId == QLatin1String("claude");
        QAction *action = new QAction(icon, localOnly ? i18n("Resumo local do PDF") : i18n("Conversar com %1", providerName), this);
        action->setObjectName(QStringLiteral("AiChat%1").arg(providerName));
        if (localOnly) {
            action->setToolTip(i18n("Mostrar resumo/contexto local sem enviar texto a provedores externos"));
            action->setWhatsThis(i18n("Abre um painel somente leitura com o contexto textual preparado localmente pelo Okular. Nenhuma chave ou chamada de rede é usada."));
        } else if (plannedOnly) {
            action->setToolTip(i18n("%1 ainda não tem chamada de API nesta etapa", providerName));
            action->setWhatsThis(i18n("Abre a janela de conversa, mas %1 ainda está documentado como provedor planejado sem integração real de API.", providerName));
        } else {
            action->setToolTip(i18n("Conversar com %1", providerName));
            action->setWhatsThis(i18n("Abre uma janela para conversar com %1 sobre o PDF atual.", providerName));
        }
        action->setEnabled(false);
        ac->addAction(actionName, action);
        d->aiChatActions.append(action);
        connect(action, &QAction::triggered, this, [this, providerId, providerName, iconPath] {
            openAiChatDialog(providerId, providerName, iconPath);
        });
    };

    addChatAction(QStringLiteral("ai_chat_local"), QStringLiteral("local"), i18n("Local"), QStringLiteral("document-preview"));
    addChatAction(QStringLiteral("ai_chat_chatgpt"), QStringLiteral("chatgpt"), QStringLiteral("ChatGPT"), QStringLiteral(":/okular-ai-translation/icons/chatgpt.svg"));
    addChatAction(QStringLiteral("ai_chat_claude"), QStringLiteral("claude"), QStringLiteral("Claude"), QStringLiteral(":/okular-ai-translation/icons/claude.svg"));
    addChatAction(QStringLiteral("ai_chat_gemini"), QStringLiteral("gemini"), QStringLiteral("Gemini"), QStringLiteral(":/okular-ai-translation/icons/gemini.svg"));
}

void PageView::setupNativeBookmarkActions(KActionCollection *ac)
{
    QAction *action = new QAction(QIcon(QStringLiteral(":/okular-ai-translation/icons/native-bookmark.svg")), i18n("Adicionar bookmark nativo ao PDF..."), this);
    action->setObjectName(QStringLiteral("NativePdfBookmark"));
    action->setToolTip(i18n("Adicionar bookmark nativo ao PDF"));
    action->setWhatsThis(i18n("Grava um item de sumário/bookmark dentro do arquivo PDF na página atual."));
    action->setEnabled(false);
    ac->addAction(QStringLiteral("pdf_add_native_bookmark"), action);
    d->nativeBookmarkAction = action;
    connect(action, &QAction::triggered, this, &PageView::addNativeBookmarkForCurrentPage);
}

void PageView::setupPageOrganizerActions(KActionCollection *ac)
{
    d->pageOrganizerDashboardAction = new QAction(QIcon::fromTheme(QStringLiteral("view-pages-overview")), i18n("Organizar páginas"), this);
    d->pageOrganizerDashboardAction->setObjectName(QStringLiteral("PdfPageOrganizerDashboard"));
    d->pageOrganizerDashboardAction->setCheckable(true);
    d->pageOrganizerDashboardAction->setIconText(i18nc("@action:button compact toolbar label", "Organizar"));
    d->pageOrganizerDashboardAction->setToolTip(i18n("Abrir dashboard de organização de páginas"));
    d->pageOrganizerDashboardAction->setWhatsThis(i18n("Alterna para uma visão geral em grade, semelhante ao Acrobat, para manipular páginas do PDF."));
    d->pageOrganizerDashboardAction->setEnabled(false);
    ac->addAction(QStringLiteral("pdf_organize_dashboard"), d->pageOrganizerDashboardAction);
    connect(d->pageOrganizerDashboardAction, &QAction::triggered, this, &PageView::enterPageOrganizerMode);

    d->pageOrganizerReturnAction = new QAction(QIcon::fromTheme(QStringLiteral("go-previous-view")), i18n("Voltar ao modo exibição"), this);
    d->pageOrganizerReturnAction->setObjectName(QStringLiteral("PdfPageOrganizerReturnToView"));
    d->pageOrganizerReturnAction->setIconText(i18nc("@action:button compact toolbar label", "Voltar"));
    d->pageOrganizerReturnAction->setToolTip(i18n("Voltar ao modo normal de exibição"));
    d->pageOrganizerReturnAction->setWhatsThis(i18n("Fecha a barra de organizar páginas e restaura o modo de exibição anterior."));
    d->pageOrganizerReturnAction->setEnabled(false);
    ac->addAction(QStringLiteral("pdf_organize_return_to_view"), d->pageOrganizerReturnAction);
    connect(d->pageOrganizerReturnAction, &QAction::triggered, this, &PageView::leavePageOrganizerMode);

    d->pageOrganizerInsertMenu = new KActionMenu(QIcon::fromTheme(QStringLiteral("document-new")), i18n("Inserir"), this);
    d->pageOrganizerInsertMenu->setObjectName(QStringLiteral("PdfPageOrganizerInsert"));
    d->pageOrganizerInsertMenu->setIconText(i18nc("@action:button compact toolbar label", "Inserir"));
    d->pageOrganizerInsertMenu->setToolTip(i18n("Inserir páginas no PDF atual"));
    d->pageOrganizerInsertMenu->setWhatsThis(i18n("Menu inicial inspirado no Foxit para inserir páginas em um PDF local."));
    d->pageOrganizerInsertMenu->setPopupMode(QToolButton::InstantPopup);
    d->pageOrganizerInsertMenu->setEnabled(false);
    ac->addAction(QStringLiteral("pdf_organize_insert"), d->pageOrganizerInsertMenu);

    auto addInsertAction = [this, ac](const QString &actionName, const QString &iconName, const QString &text, auto slot) {
        QAction *action = new QAction(QIcon::fromTheme(iconName), text, this);
        action->setObjectName(actionName);
        action->setEnabled(false);
        ac->addAction(actionName, action);
        d->pageOrganizerPdfActions.append(action);
        d->pageOrganizerInsertMenu->addAction(action);
        connect(action, &QAction::triggered, this, slot);
        return action;
    };

    addInsertAction(QStringLiteral("pdf_insert_from_file"), QStringLiteral("document-open"), i18n("De arquivo..."), &PageView::insertPagesFromFileAfterCurrentPage);
    addInsertAction(QStringLiteral("pdf_insert_blank_page"), QStringLiteral("document-new"), i18n("Página em branco"), &PageView::insertBlankPageAfterCurrentPage);

    auto addInsertPlaceholder = [this, ac](const QString &actionName, const QString &iconName, const QString &text, const QString &featureName) {
        QAction *action = new QAction(QIcon::fromTheme(iconName), text, this);
        action->setObjectName(actionName);
        action->setEnabled(false);
        ac->addAction(actionName, action);
        d->pageOrganizerPlaceholderActions.append(action);
        d->pageOrganizerInsertMenu->addAction(action);
        connect(action, &QAction::triggered, this, [this, featureName] {
            showPageOrganizerPlaceholder(featureName);
        });
        return action;
    };

    addInsertPlaceholder(QStringLiteral("pdf_insert_from_folder"), QStringLiteral("folder-open"), i18n("De pasta..."), i18n("Inserir de pasta"));
    addInsertPlaceholder(QStringLiteral("pdf_insert_from_open_files"), QStringLiteral("document-open-recent"), i18n("De arquivos abertos"), i18n("Inserir de arquivos abertos"));
    addInsertPlaceholder(QStringLiteral("pdf_insert_from_web_page"), QStringLiteral("internet-web-browser"), i18n("De página web..."), i18n("Inserir de página web"));
    addInsertPlaceholder(QStringLiteral("pdf_insert_from_scanner"), QStringLiteral("scanner"), i18n("De scanner..."), i18n("Inserir de scanner"));
    addInsertPlaceholder(QStringLiteral("pdf_insert_from_clipboard"), QStringLiteral("edit-paste"), i18n("Da área de transferência"), i18n("Inserir da área de transferência"));
    addInsertPlaceholder(QStringLiteral("pdf_insert_into_file"), QStringLiteral("document-save-as"), i18n("Em arquivo..."), i18n("Inserir em outro arquivo"));

    auto addSelectionAction = [this, ac](const QString &actionName, const QString &iconName, const QString &text, const QString &toolTip, auto slot) {
        QAction *action = new QAction(QIcon::fromTheme(iconName), text, this);
        action->setObjectName(actionName);
        action->setEnabled(false);
        action->setToolTip(toolTip);
        action->setWhatsThis(i18n("Executa esta operação nas páginas selecionadas no dashboard de organização."));
        ac->addAction(actionName, action);
        d->pageOrganizerPdfActions.append(action);
        d->pageOrganizerSelectionActions.append(action);
        connect(action, &QAction::triggered, this, slot);
        return action;
    };

    d->pageOrganizerDeleteAction = addSelectionAction(QStringLiteral("pdf_organize_delete_pages"), QStringLiteral("edit-delete"), i18n("Excluir"), i18n("Excluir as páginas selecionadas"), &PageView::deleteSelectedPages);
    d->pageOrganizerDeleteAction->setIconText(i18nc("@action:button compact toolbar label", "Excluir"));
    d->pageOrganizerExtractAction = addSelectionAction(QStringLiteral("pdf_organize_extract_pages"), QStringLiteral("document-export"), i18n("Extrair"), i18n("Extrair as páginas selecionadas para um novo PDF"), &PageView::extractSelectedPages);
    d->pageOrganizerExtractAction->setIconText(i18nc("@action:button compact toolbar label", "Extrair"));
    addSelectionAction(QStringLiteral("pdf_organize_reverse_pages"), QStringLiteral("view-refresh"), i18n("Reverter"), i18n("Reverter a ordem das páginas selecionadas"), &PageView::reverseSelectedPages)
        ->setIconText(i18nc("@action:button compact toolbar label", "Reverter"));
    addSelectionAction(QStringLiteral("pdf_organize_rearrange_pages"), QStringLiteral("view-list-icons"), i18n("Reorganizar"), i18n("Mover a seleção para uma posição informada"), &PageView::moveSelectedPagesWithDialog)
        ->setIconText(i18nc("@action:button compact toolbar label", "Reorg."));
    addSelectionAction(QStringLiteral("pdf_organize_move_pages"), QStringLiteral("transform-move"), i18n("Mover"), i18n("Mover a seleção para depois de uma página informada"), &PageView::moveSelectedPagesWithDialog)
        ->setIconText(i18nc("@action:button compact toolbar label", "Mover"));
    addSelectionAction(QStringLiteral("pdf_organize_duplicate_pages"), QStringLiteral("edit-duplicate"), i18n("Duplicar"), i18n("Duplicar as páginas selecionadas"), &PageView::duplicateSelectedPages)
        ->setIconText(i18nc("@action:button compact toolbar label", "Duplicar"));
    addSelectionAction(QStringLiteral("pdf_organize_replace_pages"), QStringLiteral("document-revert"), i18n("Substituir"), i18n("Substituir a seleção por páginas de outro PDF"), &PageView::replaceSelectedPagesFromFile)
        ->setIconText(i18nc("@action:button compact toolbar label", "Subst."));
    addSelectionAction(QStringLiteral("pdf_organize_split_pages"), QStringLiteral("view-split-left-right"), i18n("Dividir"), i18n("Salvar cada página selecionada como um PDF separado"), &PageView::splitSelectedPagesToFiles)
        ->setIconText(i18nc("@action:button compact toolbar label", "Dividir"));
    addSelectionAction(QStringLiteral("pdf_organize_swap_pages"), QStringLiteral("object-flip-horizontal"), i18n("Trocar"), i18n("Trocar exatamente duas páginas selecionadas"), &PageView::swapSelectedPages)
        ->setIconText(i18nc("@action:button compact toolbar label", "Trocar"));
    addSelectionAction(QStringLiteral("pdf_organize_interleave_pages"), QStringLiteral("format-list-ordered"), i18n("Intercalar"), i18n("Inserir páginas de outro PDF após cada página selecionada"), &PageView::interleaveSelectedPagesFromFile)
        ->setIconText(i18nc("@action:button compact toolbar label", "Intercalar"));
    d->pageOrganizerRotateLeftAction = addSelectionAction(QStringLiteral("pdf_organize_rotate_left"), QStringLiteral("object-rotate-left"), i18n("Girar à esquerda"), i18n("Girar as páginas selecionadas 90° à esquerda"), &PageView::rotateSelectedPagesCounterClockwise);
    d->pageOrganizerRotateLeftAction->setIconText(i18nc("@action:button compact toolbar label", "Girar esq."));
    d->pageOrganizerRotateRightAction = addSelectionAction(QStringLiteral("pdf_organize_rotate_right"), QStringLiteral("object-rotate-right"), i18n("Girar à direita"), i18n("Girar as páginas selecionadas 90° à direita"), &PageView::rotateSelectedPagesClockwise);
    d->pageOrganizerRotateRightAction->setIconText(i18nc("@action:button compact toolbar label", "Girar dir."));
    addSelectionAction(QStringLiteral("pdf_organize_crop_pages"), QStringLiteral("transform-crop"), i18n("Cortar páginas"), i18n("Aplicar margens de corte às páginas selecionadas"), &PageView::cropSelectedPages)
        ->setIconText(i18nc("@action:button compact toolbar label", "Cortar"));
    addSelectionAction(QStringLiteral("pdf_organize_resize_pages"), QStringLiteral("transform-scale"), i18n("Redimensionar"), i18n("Escalar páginas selecionadas para um novo tamanho"), &PageView::resizeSelectedPages)
        ->setIconText(i18nc("@action:button compact toolbar label", "Redim."));
}

void PageView::setPageOrganizerToolBarVisible(bool visible)
{
    KParts::MainWindow *mainWindow = nullptr;
    if (d->pageOrganizerDashboardAction) {
        const QList<QObject *> objects = d->pageOrganizerDashboardAction->associatedObjects();
        auto itMainWindow = std::find_if(objects.begin(), objects.end(), [](const QObject *object) {
            return qobject_cast<const KParts::MainWindow *>(object) != nullptr;
        });
        if (itMainWindow != objects.end()) {
            mainWindow = qobject_cast<KParts::MainWindow *>(*itMainWindow);
        }
    }
    if (!mainWindow) {
        mainWindow = qobject_cast<KParts::MainWindow *>(window());
    }
    if (!mainWindow) {
        return;
    }

    KToolBar *mainToolBar = mainWindow->toolBar(QStringLiteral("mainToolBar"));
    KToolBar *organizerToolBar = mainWindow->toolBar(QStringLiteral("pageOrganizerToolBar"));
    KToolBar *annotationToolBar = mainWindow->toolBar(QStringLiteral("annotationToolBar"));

    // Do not hide Okular's regular toolbars here. KToolBar visibility is user stateful,
    // and programmatically hiding annotation/main toolbars can persist across sessions.
    // The organizer gets its own transient row between the normal main toolbar and the
    // annotation toolbar: mainToolBar (1), pageOrganizerToolBar only in organizer mode
    // (2), annotationToolBar (3). We enforce the row order at runtime because Ricardo's
    // local KXMLGUI override and saved toolbar state can otherwise keep the organizer
    // squeezed beside/after the annotation toolbar.
    if (mainToolBar) {
        applyCompactMainToolBar(mainToolBar);
        mainToolBar->setVisible(true);
    }
    if (annotationToolBar) {
        annotationToolBar->setVisible(true);
    }
    if (organizerToolBar) {
        organizerToolBar->setAllowedAreas(Qt::TopToolBarArea);
        organizerToolBar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        const QSize organizerIconSize(kCompactOrganizerToolBarIconSize, kCompactOrganizerToolBarIconSize);
        organizerToolBar->setIconSize(organizerIconSize);
        for (QAction *action : organizerToolBar->actions()) {
            if (action->isSeparator()) {
                continue;
            }
            if (auto *button = qobject_cast<QToolButton *>(organizerToolBar->widgetForAction(action))) {
                button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
                polishToolButton(button, organizerIconSize, 44, 74, 0, 3, 12);
            }
        }
        if (visible) {
            if (mainWindow->toolBarArea(organizerToolBar) != Qt::TopToolBarArea) {
                mainWindow->addToolBar(Qt::TopToolBarArea, organizerToolBar);
            }
            if (annotationToolBar) {
                if (mainWindow->toolBarArea(annotationToolBar) != Qt::TopToolBarArea) {
                    mainWindow->addToolBar(Qt::TopToolBarArea, annotationToolBar);
                }
                mainWindow->insertToolBar(annotationToolBar, organizerToolBar);
                if (!mainWindow->toolBarBreak(organizerToolBar)) {
                    mainWindow->insertToolBarBreak(organizerToolBar);
                }
                if (!mainWindow->toolBarBreak(annotationToolBar)) {
                    mainWindow->insertToolBarBreak(annotationToolBar);
                }
            } else if (!mainWindow->toolBarBreak(organizerToolBar)) {
                mainWindow->insertToolBarBreak(organizerToolBar);
            }
        }
        organizerToolBar->setVisible(visible);
    }
}

void PageView::setupPdfEditActions(KActionCollection *ac)
{
    d->pdfEditDashboardAction = new QAction(QIcon::fromTheme(QStringLiteral("document-edit")), i18n("Editar PDF"), this);
    d->pdfEditDashboardAction->setObjectName(QStringLiteral("PdfEditDashboard"));
    d->pdfEditDashboardAction->setCheckable(true);
    d->pdfEditDashboardAction->setIconText(i18nc("@action:button compact toolbar label", "Editar"));
    d->pdfEditDashboardAction->setToolTip(i18n("Abrir ferramentas nativas de edição do PDF"));
    d->pdfEditDashboardAction->setWhatsThis(i18n("Alterna para uma camada de edição nativa para adicionar texto, formas, imagens, whiteout e tarjas ao PDF local."));
    d->pdfEditDashboardAction->setEnabled(false);
    ac->addAction(QStringLiteral("pdf_edit_dashboard"), d->pdfEditDashboardAction);
    connect(d->pdfEditDashboardAction, &QAction::triggered, this, &PageView::enterPdfEditMode);

    d->pdfEditReturnAction = new QAction(QIcon::fromTheme(QStringLiteral("go-previous-view")), i18n("Voltar ao modo exibição"), this);
    d->pdfEditReturnAction->setObjectName(QStringLiteral("PdfEditReturnToView"));
    d->pdfEditReturnAction->setIconText(i18nc("@action:button compact toolbar label", "Voltar"));
    d->pdfEditReturnAction->setToolTip(i18n("Fechar a barra de edição do PDF"));
    d->pdfEditReturnAction->setEnabled(false);
    ac->addAction(QStringLiteral("pdf_edit_return_to_view"), d->pdfEditReturnAction);
    connect(d->pdfEditReturnAction, &QAction::triggered, this, &PageView::leavePdfEditMode);

    d->pdfEditToolGroup = new QActionGroup(this);

    auto addToolAction = [this, ac](const QString &actionName, const QString &iconName, const QString &text, const QString &toolTip, auto slot) {
        QAction *action = new QAction(QIcon::fromTheme(iconName), text, this);
        action->setObjectName(actionName);
        action->setIconText(text);
        action->setToolTip(toolTip);
        action->setCheckable(true);
        action->setEnabled(false);
        action->setActionGroup(d->pdfEditToolGroup);
        ac->addAction(actionName, action);
        connect(action, &QAction::triggered, this, slot);
        return action;
    };

    d->pdfEditSelectAction = addToolAction(QStringLiteral("pdf_edit_select"), QStringLiteral("transform-move"), i18nc("@action:button compact toolbar label", "Selecionar"), i18n("Selecionar e mover itens de edição"), &PageView::setPdfEditToolSelect);
    d->pdfEditTextAction = addToolAction(QStringLiteral("pdf_edit_text"), QStringLiteral("insert-text"), i18nc("@action:button compact toolbar label", "Texto"), i18n("Adicionar uma caixa de texto ao PDF"), &PageView::setPdfEditToolText);
    d->pdfEditRectangleAction = addToolAction(QStringLiteral("pdf_edit_rectangle"), QStringLiteral("draw-rectangle"), i18nc("@action:button compact toolbar label", "Retângulo"), i18n("Adicionar um retângulo ao PDF"), &PageView::setPdfEditToolRectangle);
    d->pdfEditEllipseAction = addToolAction(QStringLiteral("pdf_edit_ellipse"), QStringLiteral("draw-ellipse"), i18nc("@action:button compact toolbar label", "Elipse"), i18n("Adicionar uma elipse ao PDF"), &PageView::setPdfEditToolEllipse);
    d->pdfEditLineAction = addToolAction(QStringLiteral("pdf_edit_line"), QStringLiteral("draw-line"), i18nc("@action:button compact toolbar label", "Linha"), i18n("Adicionar uma linha ao PDF"), &PageView::setPdfEditToolLine);
    d->pdfEditWhiteoutAction = addToolAction(QStringLiteral("pdf_edit_whiteout"), QStringLiteral("draw-eraser"), i18nc("@action:button compact toolbar label", "Whiteout"), i18n("Cobrir visualmente uma área com branco"), &PageView::setPdfEditToolWhiteout);
    d->pdfEditRedactionAction = addToolAction(QStringLiteral("pdf_edit_redaction"),
                                              QStringLiteral("edit-delete-shred"),
                                              i18nc("@action:button compact toolbar label", "Tarja visual"),
                                              i18n("Adicionar tarja visual; isto ainda não remove o conteúdo subjacente"),
                                              &PageView::setPdfEditToolRedaction);
    d->pdfEditImageAction = addToolAction(QStringLiteral("pdf_edit_image"), QStringLiteral("insert-image"), i18nc("@action:button compact toolbar label", "Imagem"), i18n("Adicionar uma imagem ao PDF"), &PageView::setPdfEditToolImage);
    d->pdfEditSelectAction->setChecked(true);

    auto addDocumentAction = [this, ac](const QString &actionName, const QString &iconName, const QString &text, const QString &toolTip, auto slot) {
        QAction *action = new QAction(QIcon::fromTheme(iconName), text, this);
        action->setObjectName(actionName);
        action->setIconText(text);
        action->setToolTip(toolTip);
        action->setEnabled(false);
        ac->addAction(actionName, action);
        d->pdfEditDocumentActions.append(action);
        connect(action, &QAction::triggered, this, slot);
        return action;
    };

    d->pdfEditDuplicateAction = addDocumentAction(QStringLiteral("pdf_edit_duplicate"), QStringLiteral("edit-duplicate"), i18nc("@action:button compact toolbar label", "Duplicar"), i18n("Duplicar o item selecionado"), &PageView::duplicateSelectedPdfEditItem);
    d->pdfEditDeleteAction = addDocumentAction(QStringLiteral("pdf_edit_delete"), QStringLiteral("edit-delete"), i18nc("@action:button compact toolbar label", "Excluir"), i18n("Excluir o item selecionado"), &PageView::deleteSelectedPdfEditItem);
    d->pdfEditReplaceImageAction = addDocumentAction(QStringLiteral("pdf_edit_replace_image"),
                                                    QStringLiteral("insert-image"),
                                                    i18nc("@action:button compact toolbar label", "Substituir imagem"),
                                                    i18n("Substituir a imagem selecionada por um arquivo de imagem"),
                                                    &PageView::replaceSelectedPdfEditImage);
    d->pdfEditConvertToOverlayAction = addDocumentAction(QStringLiteral("pdf_edit_convert_to_overlay"),
                                                         QStringLiteral("object-ungroup"),
                                                         i18nc("@action:button compact toolbar label", "Overlay"),
                                                         i18n("Converter o objeto original selecionado em overlay editável"),
                                                         &PageView::convertSelectedImportedPdfEditItemToOverlay);
    d->pdfEditSelectAllAction = addDocumentAction(QStringLiteral("pdf_edit_select_all"), QStringLiteral("edit-select-all"), i18nc("@action:button compact toolbar label", "Todos"), i18n("Selecionar todos os overlays pendentes"), &PageView::selectAllPdfEditItems);
    d->pdfEditCopyAction = addDocumentAction(QStringLiteral("pdf_edit_copy"), QStringLiteral("edit-copy"), i18nc("@action:button compact toolbar label", "Copiar"), i18n("Copiar overlays selecionados para a área de transferência"), &PageView::copySelectedPdfEditItems);
    d->pdfEditPasteAction = addDocumentAction(QStringLiteral("pdf_edit_paste"), QStringLiteral("edit-paste"), i18nc("@action:button compact toolbar label", "Colar"), i18n("Colar overlays da área de transferência nesta página"), &PageView::pastePdfEditItems);
    d->pdfEditPendingAction = addDocumentAction(QStringLiteral("pdf_edit_pending_operations"), QStringLiteral("view-list-text"), i18nc("@action:button compact toolbar label", "Pend."), i18n("Listar operações de edição ainda não salvas"), &PageView::showPdfEditPendingOperations);
    d->pdfEditPendingAction->setCheckable(true);
    d->pdfEditDiagnosticsAction = addDocumentAction(QStringLiteral("pdf_edit_diagnostics"),
                                                    QStringLiteral("tools-report-bug"),
                                                    i18nc("@action:button compact toolbar label", "Diagn."),
                                                    i18n("Mostrar diagnóstico local do helper e das operações de edição"),
                                                    &PageView::showPdfEditDiagnostics);
    d->pdfEditDiagnosticsAction->setCheckable(true);
    d->pdfEditUndoAction = addDocumentAction(QStringLiteral("pdf_edit_undo"), QStringLiteral("edit-undo"), i18nc("@action:button compact toolbar label", "Desfazer"), i18n("Desfazer a última alteração local"), &PageView::undoPdfEdit);
    d->pdfEditRedoAction = addDocumentAction(QStringLiteral("pdf_edit_redo"), QStringLiteral("edit-redo"), i18nc("@action:button compact toolbar label", "Refazer"), i18n("Refazer a última alteração local desfeita"), &PageView::redoPdfEdit);
    d->pdfEditEditTextAction = addDocumentAction(QStringLiteral("pdf_edit_edit_text"), QStringLiteral("document-edit"), i18nc("@action:button compact toolbar label", "Editar texto"), i18n("Editar o texto da caixa selecionada"), &PageView::editSelectedPdfEditText);
    d->pdfEditFontAction = addDocumentAction(QStringLiteral("pdf_edit_font"), QStringLiteral("preferences-desktop-font"), i18nc("@action:button compact toolbar label", "Fonte"), i18n("Alterar fonte, estilo e tamanho do texto selecionado ou de novas caixas de texto"), &PageView::editSelectedPdfEditFont);
    d->pdfEditIncreaseFontAction = addDocumentAction(QStringLiteral("pdf_edit_increase_font"), QStringLiteral("format-font-size-more"), i18nc("@action:button compact toolbar label", "A+"), i18n("Aumentar tamanho da fonte do texto selecionado ou do padrão de novas caixas (passo de 2 pt)"), &PageView::increaseSelectedPdfEditFontSize);
    d->pdfEditIncreaseFontAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Period));
    d->pdfEditDecreaseFontAction = addDocumentAction(QStringLiteral("pdf_edit_decrease_font"), QStringLiteral("format-font-size-less"), i18nc("@action:button compact toolbar label", "A−"), i18n("Diminuir tamanho da fonte do texto selecionado ou do padrão de novas caixas (passo de 2 pt)"), &PageView::decreaseSelectedPdfEditFontSize);
    d->pdfEditDecreaseFontAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Comma));
    d->pdfEditStrokeColorAction = addDocumentAction(QStringLiteral("pdf_edit_stroke_color"), QStringLiteral("format-stroke-color"), i18nc("@action:button compact toolbar label", "Linha"), i18n("Alterar cor de texto ou contorno"), &PageView::setSelectedPdfEditStrokeColor);
    d->pdfEditFillColorAction = addDocumentAction(QStringLiteral("pdf_edit_fill_color"), QStringLiteral("format-fill-color"), i18nc("@action:button compact toolbar label", "Preench."), i18n("Alterar preenchimento do item selecionado"), &PageView::setSelectedPdfEditFillColor);
    d->pdfEditLineWidthAction = addDocumentAction(QStringLiteral("pdf_edit_line_width"), QStringLiteral("format-line-width"), i18nc("@action:button compact toolbar label", "Espess."), i18n("Alterar espessura da linha"), &PageView::setSelectedPdfEditLineWidth);
    d->pdfEditSavePresetAction = addDocumentAction(QStringLiteral("pdf_edit_save_style_preset"), QStringLiteral("document-save-as"), i18nc("@action:button compact toolbar label", "Salvar estilo"), i18n("Salvar fonte, cores e espessura como preset"), &PageView::saveSelectedPdfEditStylePreset);
    d->pdfEditPresetMenu = new KActionMenu(QIcon::fromTheme(QStringLiteral("fill-color")), i18n("Preset"), this);
    d->pdfEditPresetMenu->setObjectName(QStringLiteral("PdfEditStylePreset"));
    d->pdfEditPresetMenu->setIconText(i18nc("@action:button compact toolbar label", "Preset"));
    d->pdfEditPresetMenu->setToolTip(i18n("Aplicar preset de estilo ao item selecionado"));
    d->pdfEditPresetMenu->setPopupMode(QToolButton::InstantPopup);
    d->pdfEditPresetMenu->setEnabled(false);
    ac->addAction(QStringLiteral("pdf_edit_style_preset"), d->pdfEditPresetMenu);
    d->pdfEditDocumentActions.append(d->pdfEditPresetMenu);
    rebuildPdfEditStylePresetMenu();
    d->pdfEditBringFrontAction = addDocumentAction(QStringLiteral("pdf_edit_bring_front"), QStringLiteral("object-order-front"), i18nc("@action:button compact toolbar label", "Frente"), i18n("Trazer item selecionado para a frente"), &PageView::bringSelectedPdfEditToFront);
    d->pdfEditSendBackAction = addDocumentAction(QStringLiteral("pdf_edit_send_back"), QStringLiteral("object-order-back"), i18nc("@action:button compact toolbar label", "Fundo"), i18n("Enviar item selecionado para o fundo"), &PageView::sendSelectedPdfEditToBack);
    d->pdfEditGroupAction = addDocumentAction(QStringLiteral("pdf_edit_group"), QStringLiteral("object-group"), i18nc("@action:button compact toolbar label", "Agrupar"), i18n("Agrupar itens selecionados (overlays ou objetos importados) para mover/excluir como um bloco único"), &PageView::groupSelectedPdfEditItems);
    d->pdfEditUngroupAction = addDocumentAction(QStringLiteral("pdf_edit_ungroup"), QStringLiteral("object-ungroup"), i18nc("@action:button compact toolbar label", "Desagrupar"), i18n("Desagrupar itens selecionados"), &PageView::ungroupSelectedPdfEditItems);
    d->pdfEditDiscardAllAction = addDocumentAction(QStringLiteral("pdf_edit_discard_all"), QStringLiteral("edit-clear-history"), i18nc("@action:button compact toolbar label", "Descartar"), i18n("Cancelar todas as operações pendentes"), &PageView::discardAllPdfEditOperations);
    d->pdfEditApplyAction = addDocumentAction(QStringLiteral("pdf_edit_apply"), QStringLiteral("document-save"), i18nc("@action:button compact toolbar label", "Salvar"), i18n("Salvar as edições no PDF atual"), &PageView::savePdfEditOperations);

    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &PageView::updatePdfEditActions);
}

void PageView::setPdfEditToolBarVisible(bool visible)
{
    KParts::MainWindow *mainWindow = nullptr;
    if (d->pdfEditDashboardAction) {
        const QList<QObject *> objects = d->pdfEditDashboardAction->associatedObjects();
        auto itMainWindow = std::find_if(objects.begin(), objects.end(), [](const QObject *object) {
            return qobject_cast<const KParts::MainWindow *>(object) != nullptr;
        });
        if (itMainWindow != objects.end()) {
            mainWindow = qobject_cast<KParts::MainWindow *>(*itMainWindow);
        }
    }
    if (!mainWindow) {
        mainWindow = qobject_cast<KParts::MainWindow *>(window());
    }
    if (!mainWindow) {
        return;
    }

    KToolBar *mainToolBar = mainWindow->toolBar(QStringLiteral("mainToolBar"));
    KToolBar *editToolBar = mainWindow->toolBar(QStringLiteral("pdfEditToolBar"));
    KToolBar *annotationToolBar = mainWindow->toolBar(QStringLiteral("annotationToolBar"));

    if (mainToolBar) {
        applyCompactMainToolBar(mainToolBar);
        mainToolBar->setVisible(true);
    }
    if (annotationToolBar) {
        annotationToolBar->setVisible(true);
    }
    if (editToolBar) {
        editToolBar->setAllowedAreas(Qt::TopToolBarArea);
        editToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
        const QSize editIconSize(kPdfEditToolBarIconSize, kPdfEditToolBarIconSize);
        editToolBar->setIconSize(editIconSize);
        for (QAction *action : editToolBar->actions()) {
            if (action->isSeparator()) {
                continue;
            }
            if (auto *button = qobject_cast<QToolButton *>(editToolBar->widgetForAction(action))) {
                button->setToolButtonStyle(Qt::ToolButtonIconOnly);
                polishToolButton(button, editIconSize, 30, 42, 0, 3, 12);
            }
        }
        if (visible) {
            if (mainWindow->toolBarArea(editToolBar) != Qt::TopToolBarArea) {
                mainWindow->addToolBar(Qt::TopToolBarArea, editToolBar);
            }
            if (annotationToolBar) {
                if (mainWindow->toolBarArea(annotationToolBar) != Qt::TopToolBarArea) {
                    mainWindow->addToolBar(Qt::TopToolBarArea, annotationToolBar);
                }
                mainWindow->insertToolBar(annotationToolBar, editToolBar);
                if (!mainWindow->toolBarBreak(editToolBar)) {
                    mainWindow->insertToolBarBreak(editToolBar);
                }
                if (!mainWindow->toolBarBreak(annotationToolBar)) {
                    mainWindow->insertToolBarBreak(annotationToolBar);
                }
            } else if (!mainWindow->toolBarBreak(editToolBar)) {
                mainWindow->insertToolBarBreak(editToolBar);
            }
        }
        editToolBar->setVisible(visible);
    }
}

bool PageView::hasPendingPdfEditOperations() const
{
    return d->pdfEditModel.isDirty() && d->pdfEditModel.hasPendingOperations();
}

bool PageView::savePdfEditOperations()
{
    finishPdfEditInlineTextEdit(true);
    return applyPdfEditOperations();
}

void PageView::enterPdfEditMode()
{
    if (!d->document || !d->document->isOpened() || d->document->pages() < 1) {
        displayMessage(i18n("Abra um PDF antes de editar."), QString(), PageViewMessage::Warning);
        return;
    }

    if (d->pageOrganizerMode) {
        leavePageOrganizerMode();
    }

    if (!d->pdfEditMode) {
        d->pdfEditPreviousViewMode = Okular::Settings::viewMode();
        d->pdfEditPreviousContinuousMode = getContinuousMode();
        d->pdfEditPreviousZoomMode = d->zoomMode;
        d->pdfEditPreviousZoomFactor = d->zoomFactor;
    }

    d->pdfEditMode = true;
    d->pdfEditDragging = false;
    d->pdfEditTool = PdfEditTool::Select;
    if (d->pdfEditSelectAction) {
        d->pdfEditSelectAction->setChecked(true);
    }
    if (d->pdfEditDashboardAction) {
        d->pdfEditDashboardAction->setChecked(true);
    }

    setPdfEditToolBarVisible(true);
    updatePdfEditActions();
    slotRelayoutPages();
    inspectVisiblePdfEditObjects();
    updateCursor();
    viewport()->update();
}

void PageView::leavePdfEditMode()
{
    if (!d->pdfEditMode) {
        setPdfEditToolBarVisible(false);
        return;
    }

    finishPdfEditInlineTextEdit(true);
    d->pdfEditMode = false;
    d->pdfEditDragging = false;
    d->pdfEditInspectionQueuedPages.clear();
    d->pdfEditInspectionQueue.clear();
    if (d->pdfEditInspectionTimer) {
        d->pdfEditInspectionTimer->stop();
    }
    if (d->pdfEditInspectionProcess) {
        d->pdfEditInspectionProcess->kill();
        d->pdfEditInspectionProcess->deleteLater();
        d->pdfEditInspectionProcess = nullptr;
        d->pdfEditInspectionActivePage = 0;
        d->pdfEditInspectionActivePath.clear();
    }
    d->pdfEditModel.clearSelection();
    if (d->pdfEditDashboardAction) {
        d->pdfEditDashboardAction->setChecked(false);
    }
    setPdfEditToolBarVisible(false);
    if (d->pdfEditPendingPanel) {
        d->pdfEditPendingPanel->hide();
    }
    if (d->pdfEditTextFormatPanel) {
        d->pdfEditTextFormatPanel->hide();
    }
    if (d->pdfEditTextFormatPanelToggleButton) {
        d->pdfEditTextFormatPanelToggleButton->hide();
    }
    updatePdfEditActions();

    Okular::Settings::setViewMode(d->pdfEditPreviousViewMode);
    if (d->aViewContinuous) {
        d->aViewContinuous->setChecked(d->pdfEditPreviousContinuousMode);
    }
    d->zoomMode = d->pdfEditPreviousZoomMode;
    d->zoomFactor = d->pdfEditPreviousZoomFactor;
    slotRelayoutPages();
    updateZoomText();
    if (d->pdfEditModel.isDirty()) {
        const int res = KMessageBox::warningTwoActionsCancel(this,
                                                             i18n("Há edições de PDF ainda não salvas. Deseja salvá-las antes de sair do modo Editar?"),
                                                             i18n("Salvar edições no PDF"),
                                                             KStandardGuiItem::save(),
                                                             KStandardGuiItem::discard());
        if (res == KMessageBox::PrimaryAction) {
            if (!savePdfEditOperations()) {
                d->pdfEditMode = true;
                if (d->pdfEditDashboardAction) {
                    d->pdfEditDashboardAction->setChecked(true);
                }
                setPdfEditToolBarVisible(true);
                updatePdfEditActions();
                viewport()->update();
                return;
            }
        } else if (res == KMessageBox::SecondaryAction) {
            d->pdfEditModel.clear();
            d->pdfEditInspectedPages.clear();
            d->pdfEditInspectionFailedPages.clear();
            d->pdfEditInspectionQueuedPages.clear();
            d->pdfEditInspectionQueue.clear();
            if (d->pdfEditInspectionTimer) {
                d->pdfEditInspectionTimer->stop();
            }
            d->pdfEditInspectionWarningShown = false;
            updatePdfEditActions();
            viewport()->update();
        } else {
            d->pdfEditMode = true;
            if (d->pdfEditDashboardAction) {
                d->pdfEditDashboardAction->setChecked(true);
            }
            updatePdfEditActions();
            viewport()->update();
            return;
        }
    }
    viewport()->update();
}

void PageView::setPdfEditToolSelect()
{
    d->pdfEditTool = PdfEditTool::Select;
    updateCursor();
}

void PageView::setPdfEditToolText()
{
    d->pdfEditTool = PdfEditTool::Text;
    updateCursor();
}

void PageView::setPdfEditToolRectangle()
{
    d->pdfEditTool = PdfEditTool::Rectangle;
    updateCursor();
}

void PageView::setPdfEditToolEllipse()
{
    d->pdfEditTool = PdfEditTool::Ellipse;
    updateCursor();
}

void PageView::setPdfEditToolLine()
{
    d->pdfEditTool = PdfEditTool::Line;
    updateCursor();
}

void PageView::setPdfEditToolWhiteout()
{
    d->pdfEditTool = PdfEditTool::Whiteout;
    updateCursor();
}

void PageView::setPdfEditToolRedaction()
{
    d->pdfEditTool = PdfEditTool::Redaction;
    displayMessage(i18n("Tarja visual: o texto por baixo ainda não é removido do PDF. Use apenas como marcação, não como redaction segura."),
                   QString(),
                   PageViewMessage::Warning);
    updateCursor();
}

void PageView::setPdfEditToolImage()
{
    d->pdfEditTool = PdfEditTool::Image;
    updateCursor();
}

void PageView::updatePdfEditActions()
{
    const bool hasPages = d->document && d->document->isOpened() && d->document->pages() > 0;
    const bool canMutateLocalPdf = hasPages && isLocalPdfUrl(d->document->currentDocument());
    const bool hasEditableSelection = d->pdfEditModel.hasEditableOverlaySelection();
    const bool hasEditableOverlays = d->pdfEditModel.hasEditableOverlays();
    const bool hasPendingOperations = hasPendingPdfEditOperations();
    const bool hasClipboardOverlays = pdfEditClipboardHasOverlays();

    if (d->pdfEditDashboardAction) {
        d->pdfEditDashboardAction->setEnabled(hasPages);
        d->pdfEditDashboardAction->setChecked(d->pdfEditMode);
    }
    if (d->pdfEditReturnAction) {
        d->pdfEditReturnAction->setEnabled(hasPages && d->pdfEditMode);
    }
    for (QAction *action : {d->pdfEditSelectAction, d->pdfEditTextAction, d->pdfEditRectangleAction, d->pdfEditEllipseAction, d->pdfEditLineAction, d->pdfEditWhiteoutAction, d->pdfEditRedactionAction, d->pdfEditImageAction}) {
        if (action) {
            action->setEnabled(hasPages && d->pdfEditMode);
        }
    }
    if (d->pdfEditApplyAction) {
        d->pdfEditApplyAction->setEnabled(canMutateLocalPdf && d->pdfEditMode && d->pdfEditModel.isDirty() && hasPendingOperations);
    }
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    const bool deletableSelectedItem = selectedItem && selectedItem->canDelete();
    const bool replaceableImageSelected = selectedItem && !selectedItem->removed && selectedItem->type == PdfEditItem::Type::Image && (selectedItem->isEditableOverlay() || selectedItem->canDelete());
    if (d->pdfEditDeleteAction) {
        d->pdfEditDeleteAction->setEnabled(d->pdfEditMode && deletableSelectedItem);
    }
    if (d->pdfEditReplaceImageAction) {
        d->pdfEditReplaceImageAction->setEnabled(d->pdfEditMode && replaceableImageSelected);
    }
    if (d->pdfEditConvertToOverlayAction) {
        d->pdfEditConvertToOverlayAction->setEnabled(d->pdfEditMode && selectedItem && selectedItem->isImported() && selectedItem->canDelete());
    }
    if (d->pdfEditDuplicateAction) {
        d->pdfEditDuplicateAction->setEnabled(d->pdfEditMode && hasEditableSelection);
    }
    if (d->pdfEditSelectAllAction) {
        d->pdfEditSelectAllAction->setEnabled(d->pdfEditMode && hasEditableOverlays);
    }
    if (d->pdfEditCopyAction) {
        d->pdfEditCopyAction->setEnabled(d->pdfEditMode && hasEditableSelection);
    }
    if (d->pdfEditPasteAction) {
        d->pdfEditPasteAction->setEnabled(d->pdfEditMode && hasPages && hasClipboardOverlays);
    }
    if (d->pdfEditPendingAction) {
        d->pdfEditPendingAction->setEnabled(d->pdfEditMode && hasPendingOperations);
        if (!hasPendingOperations || !d->pdfEditMode) {
            d->pdfEditPendingAction->setChecked(false);
        }
    }
    if (d->pdfEditDiagnosticsAction) {
        d->pdfEditDiagnosticsAction->setEnabled(d->pdfEditMode);
        if (!d->pdfEditMode) {
            d->pdfEditDiagnosticsAction->setChecked(false);
        }
    }
    if (d->pdfEditUndoAction) {
        d->pdfEditUndoAction->setEnabled(d->pdfEditMode && d->pdfEditModel.canUndo());
    }
    if (d->pdfEditRedoAction) {
        d->pdfEditRedoAction->setEnabled(d->pdfEditMode && d->pdfEditModel.canRedo());
    }
    const bool editableSelectedItem = selectedItem && selectedItem->isEditableOverlay();
    const bool editableImportedShapeSelected = selectedItem && selectedItem->isEditableImportedShape();
    const bool textSelected = selectedItem && selectedItem->canEditText();
    const bool overlayTextSelected = editableSelectedItem && selectedItem->type == PdfEditItem::Type::TextBox;
    const bool textToolActive = d->pdfEditMode && d->pdfEditTool == PdfEditTool::Text;
    const bool strokeStyledSelection = editableImportedShapeSelected
        || (editableSelectedItem && (selectedItem->type == PdfEditItem::Type::TextBox || selectedItem->type == PdfEditItem::Type::Shape || selectedItem->type == PdfEditItem::Type::Freehand));
    const bool fillStyledSelection = editableImportedShapeSelected
        || (editableSelectedItem && (selectedItem->type == PdfEditItem::Type::Shape || selectedItem->type == PdfEditItem::Type::Whiteout || selectedItem->type == PdfEditItem::Type::Redaction));
    if (d->pdfEditEditTextAction) {
        d->pdfEditEditTextAction->setEnabled(d->pdfEditMode && textSelected);
    }
    if (d->pdfEditFontAction) {
        d->pdfEditFontAction->setEnabled(d->pdfEditMode && (overlayTextSelected || textToolActive));
    }
    if (d->pdfEditIncreaseFontAction) {
        d->pdfEditIncreaseFontAction->setEnabled(d->pdfEditMode && (overlayTextSelected || textToolActive));
    }
    if (d->pdfEditDecreaseFontAction) {
        d->pdfEditDecreaseFontAction->setEnabled(d->pdfEditMode && (overlayTextSelected || textToolActive));
    }
    if (d->pdfEditStrokeColorAction) {
        d->pdfEditStrokeColorAction->setEnabled(d->pdfEditMode && (strokeStyledSelection || textToolActive));
    }
    if (d->pdfEditFillColorAction) {
        d->pdfEditFillColorAction->setEnabled(d->pdfEditMode && fillStyledSelection);
    }
    if (d->pdfEditLineWidthAction) {
        d->pdfEditLineWidthAction->setEnabled(d->pdfEditMode && ((editableSelectedItem && selectedItem->type == PdfEditItem::Type::Shape) || editableImportedShapeSelected));
    }
    if (d->pdfEditSavePresetAction) {
        d->pdfEditSavePresetAction->setEnabled(d->pdfEditMode && hasEditableSelection);
    }
    if (d->pdfEditPresetMenu) {
        d->pdfEditPresetMenu->setEnabled(d->pdfEditMode && (hasEditableSelection || textToolActive) && !d->pdfEditPresetMenu->menu()->actions().isEmpty());
    }
    if (d->pdfEditBringFrontAction) {
        d->pdfEditBringFrontAction->setEnabled(d->pdfEditMode && hasEditableSelection);
    }
    if (d->pdfEditSendBackAction) {
        d->pdfEditSendBackAction->setEnabled(d->pdfEditMode && hasEditableSelection);
    }
    int movableSelectedCount = 0;
    for (int id : d->pdfEditModel.selectedIds()) {
        const PdfEditItem *candidate = d->pdfEditModel.itemById(id);
        if (candidate && !candidate->removed && candidate->canMove()) {
            ++movableSelectedCount;
        }
    }
    if (d->pdfEditGroupAction) {
        d->pdfEditGroupAction->setEnabled(d->pdfEditMode && movableSelectedCount > 1);
    }
    if (d->pdfEditUngroupAction) {
        d->pdfEditUngroupAction->setEnabled(d->pdfEditMode && d->pdfEditModel.hasSelectedGroup());
    }
    if (d->pdfEditDiscardAllAction) {
        d->pdfEditDiscardAllAction->setEnabled(d->pdfEditMode && hasPendingOperations);
    }
    const bool pending = hasPendingPdfEditOperations();
    if (pending != d->pdfEditPendingNotified) {
        d->pdfEditPendingNotified = pending;
        Q_EMIT pdfEditPendingChanged(pending);
    }
    updatePdfEditFloatingWidgets();
}

void PageView::inspectVisiblePdfEditObjects()
{
    if (!d->pdfEditMode || !d->document || !d->document->isOpened() || d->document->pages() < 1 || d->visibleItems.isEmpty()) {
        return;
    }

    QString pdfPath;
    if (!isLocalPdfUrl(d->document->currentDocument(), &pdfPath)) {
        if (!d->pdfEditInspectionWarningShown) {
            d->pdfEditInspectionWarningShown = true;
            displayMessage(i18n("A importação de objetos originais só funciona com PDFs locais nesta versão inicial."), QString(), PageViewMessage::Warning);
        }
        return;
    }

    QList<int> requestedPages;
    QSet<int> requestedPageSet;
    for (const PageViewItem *pageItem : std::as_const(d->visibleItems)) {
        if (!pageItem) {
            continue;
        }
        const int pageNumber = pageItem->pageNumber() + 1;
        if (d->pdfEditInspectedPages.contains(pageNumber) || d->pdfEditInspectionFailedPages.contains(pageNumber) || d->pdfEditInspectionActivePage == pageNumber) {
            continue;
        }
        if (!requestedPageSet.contains(pageNumber)) {
            requestedPages.append(pageNumber);
            requestedPageSet.insert(pageNumber);
        }
    }

    // Keep the importer viewport-driven. During a fast page turn, discard stale
    // queued pages the user merely passed through; the current viewport should
    // be inspected first once the active helper process finishes.
    d->pdfEditInspectionQueue = requestedPages;
    d->pdfEditInspectionQueuedPages = requestedPageSet;

    if (!d->pdfEditInspectionQueue.isEmpty() && !d->pdfEditInspectionProcess && d->pdfEditInspectionTimer) {
        // Do not run the importer in the scrollbar/pixmap request call stack. A
        // short debounce lets fast page turns settle and keeps PDF Edit mode as
        // fluid as the normal reader while original objects are imported lazily.
        d->pdfEditInspectionTimer->start(120);
    }
}

void PageView::startNextPdfEditInspection()
{
    if (!d->pdfEditMode || d->pdfEditInspectionProcess || d->pdfEditInspectionQueue.isEmpty() || !d->document || !d->document->isOpened()) {
        return;
    }

    QString pdfPath;
    if (!isLocalPdfUrl(d->document->currentDocument(), &pdfPath)) {
        return;
    }

    const int pageNumber = d->pdfEditInspectionQueue.takeFirst();
    d->pdfEditInspectionQueuedPages.remove(pageNumber);
    if (pageNumber < 1 || d->pdfEditInspectedPages.contains(pageNumber) || d->pdfEditInspectionFailedPages.contains(pageNumber)) {
        QTimer::singleShot(0, this, &PageView::startNextPdfEditInspection);
        return;
    }

    const QString helper = d->pdfEditController.helperPath();
    if (helper.isEmpty()) {
        d->pdfEditInspectionFailedPages.insert(pageNumber);
        if (!d->pdfEditInspectionWarningShown) {
            d->pdfEditInspectionWarningShown = true;
            displayMessage(i18n("Helper okular-pdf-edit nao encontrado."), QString(), PageViewMessage::Warning);
        }
        QTimer::singleShot(0, this, &PageView::startNextPdfEditInspection);
        return;
    }

    auto *process = new QProcess(this);
    d->pdfEditInspectionProcess = process;
    d->pdfEditInspectionActivePage = pageNumber;
    d->pdfEditInspectionActivePath = pdfPath;

    process->setProgram(helper);
    process->setArguments(QStringList {QStringLiteral("inspect-page"), pdfPath, QStringLiteral("--page"), QString::number(pageNumber)});
    connect(process, &QProcess::finished, this, [this, process, pageNumber, pdfPath](int exitCode, QProcess::ExitStatus exitStatus) {
        finishPdfEditInspection(process, pageNumber, pdfPath, exitCode, exitStatus);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, pageNumber, pdfPath](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finishPdfEditInspection(process, pageNumber, pdfPath, -1, QProcess::CrashExit);
        }
    });
    process->start();
}

void PageView::finishPdfEditInspection(QProcess *process, int pageNumber, const QString &pdfPath, int exitCode, QProcess::ExitStatus exitStatus)
{
    if (!process) {
        return;
    }
    if (d->pdfEditInspectionProcess != process) {
        process->deleteLater();
        return;
    }

    d->pdfEditInspectionProcess = nullptr;
    d->pdfEditInspectionActivePage = 0;
    d->pdfEditInspectionActivePath.clear();

    bool imported = false;
    QString errorText;
    if (d->pdfEditMode && d->document && d->document->isOpened()) {
        QString currentPdfPath;
        const bool sameDocument = isLocalPdfUrl(d->document->currentDocument(), &currentPdfPath) && currentPdfPath == pdfPath;
        const QString stdoutText = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        const QString stderrText = QString::fromUtf8(process->readAllStandardError()).trimmed();
        if (sameDocument && exitStatus == QProcess::NormalExit && exitCode == 0) {
            const QJsonDocument document = QJsonDocument::fromJson(stdoutText.toUtf8());
            const QJsonObject object = document.object();
            if (document.isObject() && object.value(QStringLiteral("ok")).toBool(false) && d->pdfEditModel.importObjectsFromInspection(object)) {
                d->pdfEditInspectedPages.insert(pageNumber);
                imported = true;
            } else {
                errorText = stdoutText.isEmpty() ? i18n("Helper okular-pdf-edit nao retornou JSON de inspecao.") : stdoutText;
            }
        } else if (sameDocument) {
            errorText = stderrText.isEmpty() ? stdoutText : stderrText;
        }

        if (sameDocument && !imported) {
            d->pdfEditInspectionFailedPages.insert(pageNumber);
            if (!d->pdfEditInspectionWarningShown) {
                d->pdfEditInspectionWarningShown = true;
                displayMessage(i18n("Não foi possível importar objetos originais desta página."), errorText, PageViewMessage::Warning);
            }
        }
    }

    process->deleteLater();

    if (imported) {
        updatePdfEditActions();
        viewport()->update();
    }
    if (d->pdfEditMode && !d->pdfEditInspectionQueue.isEmpty()) {
        QTimer::singleShot(0, this, &PageView::startNextPdfEditInspection);
    }
}

QRectF PageView::pdfEditItemRectOnPage(const PageViewItem *pageItem, const QRectF &normalizedRect) const
{
    if (!pageItem) {
        return {};
    }
    const QRect pageGeometry = pageItem->uncroppedGeometry();
    return QRectF(pageGeometry.left() + normalizedRect.left() * pageGeometry.width(),
                  pageGeometry.top() + normalizedRect.top() * pageGeometry.height(),
                  normalizedRect.width() * pageGeometry.width(),
                  normalizedRect.height() * pageGeometry.height());
}

int PageView::pdfEditHandleAt(const PageViewItem *pageItem, const QPointF &normalizedPoint) const
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    if (!pageItem || !selectedItem || !selectedItem->canMove() || selectedItem->page != pageItem->pageNumber() + 1) {
        return static_cast<int>(PdfEditHandle::None);
    }

    const QRect pageGeometry = pageItem->uncroppedGeometry();
    const QPointF contentPoint(pageGeometry.left() + normalizedPoint.x() * pageGeometry.width(), pageGeometry.top() + normalizedPoint.y() * pageGeometry.height());
    const QRectF itemRect = pdfEditItemRectOnPage(pageItem, selectedItem->normalizedRect());
    constexpr qreal handleSize = 11.0;
    const auto handleContains = [contentPoint, handleSize](const QPointF &handlePoint) {
        return QRectF(handlePoint.x() - handleSize / 2, handlePoint.y() - handleSize / 2, handleSize, handleSize).contains(contentPoint);
    };

    const QPointF topCenter(itemRect.center().x(), itemRect.top());
    const QPointF rightCenter(itemRect.right(), itemRect.center().y());
    const QPointF bottomCenter(itemRect.center().x(), itemRect.bottom());
    const QPointF leftCenter(itemRect.left(), itemRect.center().y());

    if (selectedItem->canResize() && handleContains(itemRect.topLeft())) {
        return static_cast<int>(PdfEditHandle::TopLeft);
    }
    if (selectedItem->canResize() && handleContains(topCenter)) {
        return static_cast<int>(PdfEditHandle::Top);
    }
    if (selectedItem->canResize() && handleContains(itemRect.topRight())) {
        return static_cast<int>(PdfEditHandle::TopRight);
    }
    if (selectedItem->canResize() && handleContains(rightCenter)) {
        return static_cast<int>(PdfEditHandle::Right);
    }
    if (selectedItem->canResize() && handleContains(itemRect.bottomRight())) {
        return static_cast<int>(PdfEditHandle::BottomRight);
    }
    if (selectedItem->canResize() && handleContains(bottomCenter)) {
        return static_cast<int>(PdfEditHandle::Bottom);
    }
    if (selectedItem->canResize() && handleContains(itemRect.bottomLeft())) {
        return static_cast<int>(PdfEditHandle::BottomLeft);
    }
    if (selectedItem->canResize() && handleContains(leftCenter)) {
        return static_cast<int>(PdfEditHandle::Left);
    }
    if (selectedItem->canMove() && itemRect.contains(contentPoint)) {
        return static_cast<int>(PdfEditHandle::Move);
    }
    return static_cast<int>(PdfEditHandle::None);
}

QRectF PageView::pdfEditResizedRect(const QRectF &originalRect, int handle, const QPointF &currentPoint) const
{
    QRectF rect = originalRect.normalized();
    const QPointF point(qBound(0.0, currentPoint.x(), 1.0), qBound(0.0, currentPoint.y(), 1.0));
    switch (static_cast<PdfEditHandle>(handle)) {
    case PdfEditHandle::TopLeft:
        rect.setTopLeft(point);
        break;
    case PdfEditHandle::Top:
        rect.setTop(point.y());
        break;
    case PdfEditHandle::TopRight:
        rect.setTopRight(point);
        break;
    case PdfEditHandle::Right:
        rect.setRight(point.x());
        break;
    case PdfEditHandle::BottomRight:
        rect.setBottomRight(point);
        break;
    case PdfEditHandle::Bottom:
        rect.setBottom(point.y());
        break;
    case PdfEditHandle::BottomLeft:
        rect.setBottomLeft(point);
        break;
    case PdfEditHandle::Left:
        rect.setLeft(point.x());
        break;
    case PdfEditHandle::None:
    case PdfEditHandle::Move:
        break;
    }
    return rect.normalized();
}

bool PageView::pdfEditNormalizedPointAt(const QPoint &contentPoint, PageViewItem **pageItem, QPointF *normalizedPoint)
{
    PageViewItem *pickedItem = pickItemOnPoint(contentPoint.x(), contentPoint.y());
    if (!pickedItem) {
        return false;
    }

    if (pageItem) {
        *pageItem = pickedItem;
    }
    if (normalizedPoint) {
        normalizedPoint->setX(qBound(0.0, pickedItem->absToPageX(contentPoint.x()), 1.0));
        normalizedPoint->setY(qBound(0.0, pickedItem->absToPageY(contentPoint.y()), 1.0));
    }
    return true;
}

QRectF PageView::pdfEditSnappedRect(PageViewItem *pageItem, const QRectF &candidateRect, bool moving)
{
    d->pdfEditSnapGuides.clear();
    if (!pageItem) {
        return candidateRect.normalized();
    }

    const int pageNumber = pageItem->pageNumber() + 1;
    const QRect pageGeometry = pageItem->uncroppedGeometry();
    if (pageGeometry.width() <= 0 || pageGeometry.height() <= 0) {
        return candidateRect.normalized();
    }

    QRectF rect = candidateRect.normalized();
    const double thresholdX = qMin(0.02, 7.0 / pageGeometry.width());
    const double thresholdY = qMin(0.02, 7.0 / pageGeometry.height());

    QList<double> xTargets {0.0, 0.5, 1.0};
    QList<double> yTargets {0.0, 0.5, 1.0};
    QSet<int> movingIds;
    for (int id : d->pdfEditModel.selectedIds()) {
        const PdfEditItem *selectedItem = d->pdfEditModel.itemById(id);
        if (selectedItem && selectedItem->isEditableOverlay()) {
            movingIds.insert(id);
        }
    }
    for (const PdfEditItem &item : d->pdfEditModel.itemsForPage(pageNumber)) {
        if (movingIds.contains(item.id)) {
            continue;
        }
        const QRectF itemRect = item.normalizedRect();
        xTargets.append(itemRect.left());
        xTargets.append(itemRect.center().x());
        xTargets.append(itemRect.right());
        yTargets.append(itemRect.top());
        yTargets.append(itemRect.center().y());
        yTargets.append(itemRect.bottom());
    }

    auto snapAxis = [](const QList<double> &targets, const QList<QPair<double, int>> &sources, double threshold, double *delta, int *sourceKind, double *targetValue) {
        double bestDiff = threshold + 1.0;
        int bestKind = -1;
        double bestTarget = 0.0;
        double bestSource = 0.0;
        for (const auto &source : sources) {
            for (double target : targets) {
                const double diff = qAbs(source.first - target);
                if (diff < bestDiff && diff <= threshold) {
                    bestDiff = diff;
                    bestKind = source.second;
                    bestTarget = target;
                    bestSource = source.first;
                }
            }
        }
        if (bestKind < 0) {
            return false;
        }
        *delta = bestTarget - bestSource;
        *sourceKind = bestKind;
        *targetValue = bestTarget;
        return true;
    };

    QList<QPair<double, int>> xSources;
    QList<QPair<double, int>> ySources;
    if (moving) {
        xSources = {{rect.left(), 0}, {rect.center().x(), 1}, {rect.right(), 2}};
        ySources = {{rect.top(), 0}, {rect.center().y(), 1}, {rect.bottom(), 2}};
    } else {
        xSources = {{rect.left(), 0}, {rect.right(), 2}};
        ySources = {{rect.top(), 0}, {rect.bottom(), 2}};
    }

    double delta = 0.0;
    int sourceKind = -1;
    double target = 0.0;
    if (snapAxis(xTargets, xSources, thresholdX, &delta, &sourceKind, &target)) {
        if (moving || sourceKind == 1) {
            rect.translate(delta, 0.0);
        } else if (sourceKind == 0) {
            rect.setLeft(target);
        } else {
            rect.setRight(target);
        }
        d->pdfEditSnapGuides.append(PdfEditGuideLine {pageNumber, QLineF(QPointF(target, 0.0), QPointF(target, 1.0))});
    }
    if (snapAxis(yTargets, ySources, thresholdY, &delta, &sourceKind, &target)) {
        if (moving || sourceKind == 1) {
            rect.translate(0.0, delta);
        } else if (sourceKind == 0) {
            rect.setTop(target);
        } else {
            rect.setBottom(target);
        }
        d->pdfEditSnapGuides.append(PdfEditGuideLine {pageNumber, QLineF(QPointF(0.0, target), QPointF(1.0, target))});
    }

    return rect.normalized();
}

namespace
{
void paintPdfEditSelectionHandles(QPainter *p, const QRectF &overlayRect, bool active)
{
    const QColor selectionColor = active ? QColor(39, 120, 196) : QColor(84, 150, 198);
    QPen handlePen(selectionColor);
    handlePen.setWidth(2);
    handlePen.setStyle(Qt::DashLine);
    p->setPen(handlePen);
    p->setBrush(Qt::NoBrush);
    p->drawRect(overlayRect.adjusted(-2, -2, 2, 2));

    p->setPen(QPen(selectionColor, 1));
    p->setBrush(QColor(255, 255, 255));
    const qreal handleSize = active ? 7.0 : 5.0;
    const QList<QPointF> handlePoints {
        overlayRect.topLeft(),
        QPointF(overlayRect.center().x(), overlayRect.top()),
        overlayRect.topRight(),
        QPointF(overlayRect.right(), overlayRect.center().y()),
        overlayRect.bottomRight(),
        QPointF(overlayRect.center().x(), overlayRect.bottom()),
        overlayRect.bottomLeft(),
        QPointF(overlayRect.left(), overlayRect.center().y()),
    };
    for (const QPointF &handlePoint : handlePoints) {
        p->drawRect(QRectF(handlePoint.x() - handleSize / 2, handlePoint.y() - handleSize / 2, handleSize, handleSize));
    }
}

void paintPdfEditImportedBounds(QPainter *p, const QRectF &overlayRect, bool active)
{
    const QColor outline = active ? QColor(214, 106, 38, 230) : QColor(20, 142, 160, 205);
    QColor fill = outline;
    fill.setAlpha(active ? 34 : 22);

    p->setBrush(fill);
    QPen pen(outline, active ? 2.2 : 1.4, Qt::DashLine);
    pen.setDashPattern(active ? QList<qreal> {5.0, 2.5} : QList<qreal> {3.0, 3.0});
    p->setPen(pen);
    p->drawRect(overlayRect.adjusted(-1.5, -1.5, 1.5, 1.5));
}

void paintPdfEditImportedPreview(QPainter *p, const PdfEditItem &item, const QRectF &overlayRect)
{
    if (item.previewImage.isNull()) {
        return;
    }
    p->save();
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    p->drawImage(overlayRect, item.previewImage);
    p->restore();
}

QColor pdfEditEstimatedPageBackground(const QImage &previewImage)
{
    // Sample the outermost ring of the preview thumbnail to estimate the page
    // background color. The previewImage is a crop of the rendered page that
    // contains the imported object plus the slack pixels around it; the
    // outermost ring is dominated by background, not by glyph/path pixels.
    if (previewImage.isNull() || previewImage.width() < 2 || previewImage.height() < 2) {
        return QColor(Qt::white);
    }

    QImage rgb = previewImage.format() == QImage::Format_ARGB32 || previewImage.format() == QImage::Format_RGB32
        ? previewImage
        : previewImage.convertToFormat(QImage::Format_ARGB32);

    qint64 totalR = 0;
    qint64 totalG = 0;
    qint64 totalB = 0;
    qint64 brightestSum = -1;
    QColor brightest(Qt::white);
    int samples = 0;
    const int width = rgb.width();
    const int height = rgb.height();
    const int stepX = qMax(1, width / 32);
    const int stepY = qMax(1, height / 32);

    auto consider = [&](int x, int y) {
        const QRgb pixel = rgb.pixel(x, y);
        if (qAlpha(pixel) < 16) {
            return;
        }
        const int r = qRed(pixel);
        const int g = qGreen(pixel);
        const int b = qBlue(pixel);
        totalR += r;
        totalG += g;
        totalB += b;
        ++samples;
        const qint64 sum = static_cast<qint64>(r) + g + b;
        if (sum > brightestSum) {
            brightestSum = sum;
            brightest = QColor(r, g, b);
        }
    };

    for (int x = 0; x < width; x += stepX) {
        consider(x, 0);
        consider(x, height - 1);
    }
    for (int y = 0; y < height; y += stepY) {
        consider(0, y);
        consider(width - 1, y);
    }

    if (samples == 0) {
        return QColor(Qt::white);
    }

    const QColor average(static_cast<int>(totalR / samples), static_cast<int>(totalG / samples), static_cast<int>(totalB / samples));
    // Page backgrounds tend to be the brightest colors on the perimeter; the
    // average gets pulled darker by glyph/border fragments. Bias toward the
    // brightest sampled color to avoid tinting the whiteout when the rect
    // happens to clip a glyph at one corner.
    return QColor((average.red() + brightest.red() * 2) / 3,
                  (average.green() + brightest.green() * 2) / 3,
                  (average.blue() + brightest.blue() * 2) / 3);
}

void paintPdfEditImportedOriginalWhiteout(QPainter *p, const QRectF &originalRect, const QColor &background)
{
    p->save();
    p->setPen(Qt::NoPen);
    p->setBrush(background.isValid() ? background : QColor(Qt::white));
    p->drawRect(originalRect);
    p->restore();
}

void paintPdfEditItem(QPainter *p, const PageViewItem *pageItem, const PdfEditItem &item, const QRectF &overlayRect, const QWidget *widget = nullptr)
{
    QColor stroke = item.strokeColor;
    stroke.setAlphaF(qBound(0.0, item.opacity, 1.0));
    QColor fill = item.fillColor;
    if (item.type == PdfEditItem::Type::Whiteout && fill.alpha() == 0) {
        fill = QColor(Qt::white);
    } else if (item.type == PdfEditItem::Type::Redaction && fill.alpha() == 0) {
        fill = QColor(Qt::black);
    }
    fill.setAlphaF(item.type == PdfEditItem::Type::Shape ? item.fillColor.alphaF() * qBound(0.0, item.opacity, 1.0) : qBound(0.0, item.opacity, 1.0));

    p->setPen(QPen(stroke, item.lineWidth));
    if (fill.alpha() == 0) {
        p->setBrush(Qt::NoBrush);
    } else {
        p->setBrush(QBrush(fill));
    }

    switch (item.type) {
    case PdfEditItem::Type::TextBox: {
        const QFont overlayFont = pdfEditQtPreviewFont(item, pageItem, widget);
        p->setFont(overlayFont);
        p->setPen(stroke);
        // Match the helper's baseline placement: cap height aligns with the
        // top of the rect plus a small font-proportional padding (5% of em).
        const double scale = pdfEditPdfPointToPixelScale(pageItem, widget);
        const double topPaddingPx = qMax(1.0, item.fontSize * 0.05 * (scale > 0.0 ? scale : 1.0));
        const QRectF textRect = overlayRect.adjusted(topPaddingPx, topPaddingPx, -topPaddingPx, -topPaddingPx);
        p->drawText(textRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, item.text);
        break;
    }
    case PdfEditItem::Type::Shape:
        if (item.shape == QLatin1String("ellipse")) {
            p->drawEllipse(overlayRect);
        } else if (item.shape == QLatin1String("line")) {
            p->drawLine(overlayRect.topLeft(), overlayRect.bottomRight());
        } else {
            p->drawRect(overlayRect);
        }
        break;
    case PdfEditItem::Type::Image: {
        const QImage image(item.imagePath);
        if (!image.isNull()) {
            p->drawImage(overlayRect, image);
        } else {
            p->setPen(QPen(QColor(164, 68, 68), 1.5, Qt::DashLine));
            p->setBrush(QColor(255, 240, 240, 160));
            p->drawRect(overlayRect);
        }
        break;
    }
    case PdfEditItem::Type::Freehand: {
        const QRect pageGeometry = pageItem->uncroppedGeometry();
        QPainterPath path;
        bool first = true;
        for (const QPointF &point : item.points) {
            const QPointF mapped(pageGeometry.left() + point.x() * pageGeometry.width(), pageGeometry.top() + point.y() * pageGeometry.height());
            if (first) {
                path.moveTo(mapped);
                first = false;
            } else {
                path.lineTo(mapped);
            }
        }
        p->drawPath(path);
        break;
    }
    case PdfEditItem::Type::Whiteout:
    case PdfEditItem::Type::Redaction:
        p->setPen(Qt::NoPen);
        p->drawRect(overlayRect);
        break;
    }
}
}

void PageView::drawPdfEditOverlays(QPainter *p, const QRect &contentsRect)
{
    if (d->pdfEditModel.isEmpty()) {
        return;
    }

    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);

    const QList<int> selectedIds = d->pdfEditMode ? d->pdfEditModel.selectedIds() : QList<int> {};
    QList<PdfEditItem> items = d->pdfEditModel.items();
    std::sort(items.begin(), items.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        if (left.page == right.page) {
            return left.zOrder < right.zOrder;
        }
        return left.page < right.page;
    });

    auto overlayRectForItem = [this, contentsRect](const PdfEditItem &item, const PageViewItem **pageItem, QRectF *overlayRect) {
        *pageItem = d->items.value(item.page - 1, nullptr);
        if (!*pageItem || !(*pageItem)->isVisible()) {
            return false;
        }

        *overlayRect = pdfEditItemRectOnPage(*pageItem, item.normalizedRect());
        return overlayRect->intersects(QRectF(contentsRect).adjusted(-12, -12, 12, 12));
    };

    for (const PdfEditItem &item : std::as_const(items)) {
        if (!d->pdfEditMode || !item.isImported()) {
            continue;
        }
        const PageViewItem *pageItem = d->items.value(item.page - 1, nullptr);
        if (!pageItem || !pageItem->isVisible()) {
            continue;
        }

        const bool geometryChanged = !item.removed && (item.geometryEdited || item.normalizedRect() != item.originalRect.normalized());
        const bool activeInlineImportedTextEdit = !item.removed && item.id == d->pdfEditInlineTextItemId && item.type == PdfEditItem::Type::TextBox && item.isImported();
        const bool visualTextFallbackPreview = !item.removed && item.hasPendingImportedVisualTextEdit();
        const bool removed = item.removed;
        const QRectF expandedContents = QRectF(contentsRect).adjusted(-12, -12, 12, 12);

        // Mask the original location with a live whiteout when the user is moving
        // or deleting the imported object. Without this, Poppler keeps rendering
        // the original glyphs/path under the moved preview (the helper applies the
        // same whiteout on save, but the UI was waiting until then to update).
        if ((geometryChanged || removed || activeInlineImportedTextEdit || visualTextFallbackPreview) && item.originalRect.isValid()) {
            const QRectF originalScreenRect = pdfEditItemRectOnPage(pageItem, item.originalRect.normalized());
            if (originalScreenRect.intersects(expandedContents)) {
                const QColor background = pdfEditEstimatedPageBackground(item.previewImage);
                paintPdfEditImportedOriginalWhiteout(p, originalScreenRect, background);
            }
        }

        if (removed) {
            continue;
        }

        QRectF overlayRect;
        if (!overlayRectForItem(item, &pageItem, &overlayRect)) {
            continue;
        }

        const bool active = selectedIds.contains(item.id) || item.textEdited || item.shapeEdited;
        if (geometryChanged) {
            paintPdfEditImportedPreview(p, item, overlayRect);
        } else if (visualTextFallbackPreview && item.id != d->pdfEditInlineTextItemId) {
            paintPdfEditItem(p, pageItem, item, overlayRect, this);
        }
        paintPdfEditImportedBounds(p, overlayRect, active);
        if (selectedIds.contains(item.id) && item.isEditableImportedShape()) {
            paintPdfEditSelectionHandles(p, overlayRect, item.id == d->pdfEditModel.selectedId());
        } else if (selectedIds.contains(item.id) && item.canResize()) {
            paintPdfEditSelectionHandles(p, overlayRect, item.id == d->pdfEditModel.selectedId());
        }
    }

    const bool paintEditableOverlayContents = d->pdfEditModel.isDirty();
    for (const PdfEditItem &item : std::as_const(items)) {
        if (!item.isEditableOverlay() || item.removed) {
            continue;
        }
        const PageViewItem *pageItem = d->items.value(item.page - 1, nullptr);
        QRectF overlayRect;
        if (!overlayRectForItem(item, &pageItem, &overlayRect)) {
            continue;
        }

        // Once the helper has saved overlays into the PDF, Poppler already
        // renders that content. Repainting the clean overlay on top makes text
        // look larger/bolder after Save, even when coordinates match.
        if (paintEditableOverlayContents && item.id != d->pdfEditInlineTextItemId) {
            paintPdfEditItem(p, pageItem, item, overlayRect, this);
        }

        if (selectedIds.contains(item.id)) {
            paintPdfEditSelectionHandles(p, overlayRect, item.id == d->pdfEditModel.selectedId());
        }
    }

    if (d->pdfEditMode && !d->pdfEditSnapGuides.isEmpty()) {
        QPen guidePen(QColor(210, 66, 130, 210), 1.5, Qt::DashLine);
        p->setPen(guidePen);
        p->setBrush(Qt::NoBrush);
        for (const PdfEditGuideLine &guide : std::as_const(d->pdfEditSnapGuides)) {
            const PageViewItem *pageItem = d->items.value(guide.page - 1, nullptr);
            if (!pageItem || !pageItem->isVisible()) {
                continue;
            }
            const QRect pageGeometry = pageItem->uncroppedGeometry();
            const QPointF p1(pageGeometry.left() + guide.line.p1().x() * pageGeometry.width(), pageGeometry.top() + guide.line.p1().y() * pageGeometry.height());
            const QPointF p2(pageGeometry.left() + guide.line.p2().x() * pageGeometry.width(), pageGeometry.top() + guide.line.p2().y() * pageGeometry.height());
            p->drawLine(QLineF(p1, p2));
        }
    }

    p->restore();
}

void PageView::ensurePdfEditTextFormatPanel()
{
    if (d->pdfEditTextFormatPanel) {
        return;
    }
    d->pdfEditTextFormatPlaceholders.clear();

    auto *panel = new QFrame(viewport());
    panel->setObjectName(QStringLiteral("pdfEditTextFormatPanel"));
    panel->setFrameShape(QFrame::StyledPanel);
    panel->setAutoFillBackground(true);
    panel->setStyleSheet(QStringLiteral("QFrame#pdfEditTextFormatPanel { background: palette(window); border-left: 1px solid palette(mid); border-top: 0; border-right: 0; border-bottom: 0; border-radius: 0; }"
                                        "QFrame#pdfEditTextFormatPanel QToolButton { padding: 3px; }"));

    auto *toggleButton = new QToolButton(viewport());
    toggleButton->setObjectName(QStringLiteral("pdfEditTextFormatPanelToggleButton"));
    toggleButton->setAutoRaise(true);
    toggleButton->setText(QStringLiteral("›"));
    toggleButton->setToolTip(i18n("Ocultar painel de formatação"));
    toggleButton->setFixedSize(QSize(22, 58));
    toggleButton->setStyleSheet(QStringLiteral("QToolButton#pdfEditTextFormatPanelToggleButton { background: palette(window); border: 1px solid palette(mid); border-right: 0; border-top-left-radius: 4px; border-bottom-left-radius: 4px; font-weight: bold; }"));
    connect(toggleButton, &QToolButton::clicked, this, [this] {
        d->pdfEditTextFormatPanelCollapsed = !d->pdfEditTextFormatPanelCollapsed;
        updatePdfEditFloatingWidgets();
        viewport()->update();
    });

    auto *outer = new QVBoxLayout(panel);
    outer->setContentsMargins(10, 10, 10, 10);
    outer->setSpacing(8);

    auto *headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(6);
    auto *sectionTitle = new QLabel(i18nc("@title:group", "Estilo do texto"), panel);
    {
        QFont f = sectionTitle->font();
        f.setBold(true);
        sectionTitle->setFont(f);
    }
    headerRow->addWidget(sectionTitle);
    headerRow->addStretch(1);
    outer->addLayout(headerRow);

    const QString placeholderTip = i18n("Em breve neste fork — ainda não suportado.");
    auto markPlaceholder = [this, &placeholderTip](QWidget *w) {
        w->setEnabled(false);
        const QString existing = w->toolTip();
        w->setToolTip(existing.isEmpty() ? placeholderTip : existing + QLatin1Char('\n') + placeholderTip);
        d->pdfEditTextFormatPlaceholders.append(w);
    };

    auto makeIconButton = [panel](const QString &iconName, const QString &fallbackText, const QString &tooltip, bool checkable) {
        auto *btn = new QToolButton(panel);
        const QIcon icon = QIcon::fromTheme(iconName);
        if (!icon.isNull()) {
            btn->setIcon(icon);
            btn->setIconSize(QSize(16, 16));
            btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        } else if (!fallbackText.isEmpty()) {
            btn->setText(fallbackText);
        }
        btn->setCheckable(checkable);
        btn->setToolTip(tooltip);
        btn->setMinimumSize(QSize(30, 28));
        btn->setAutoRaise(true);
        return btn;
    };

    auto makeStyleToggle = [panel](const QString &text, const QString &tooltip) {
        auto *btn = new QToolButton(panel);
        btn->setText(text);
        btn->setCheckable(true);
        btn->setToolTip(tooltip);
        btn->setMinimumSize(QSize(32, 28));
        btn->setAutoRaise(true);
        return btn;
    };

    auto makePlaceholderSpin = [panel, &markPlaceholder](const QString &tooltip) {
        auto *spin = new QDoubleSpinBox(panel);
        spin->setRange(0.0, 100.0);
        spin->setDecimals(2);
        spin->setSingleStep(0.5);
        spin->setValue(0.0);
        spin->setToolTip(tooltip);
        markPlaceholder(spin);
        return spin;
    };

    auto makeIconLabel = [panel](const QString &iconName, const QString &fallback, const QString &tooltip) {
        auto *lbl = new QLabel(panel);
        const QIcon icon = QIcon::fromTheme(iconName);
        if (!icon.isNull()) {
            lbl->setPixmap(icon.pixmap(16, 16));
        } else {
            lbl->setText(fallback);
        }
        lbl->setToolTip(tooltip);
        lbl->setFixedWidth(20);
        return lbl;
    };

    // Linha 1: combo de fonte ocupando largura cheia.
    d->pdfEditTextFormatFamilyCombo = new QFontComboBox(panel);
    d->pdfEditTextFormatFamilyCombo->setToolTip(i18n("Fonte da caixa de texto"));
    outer->addWidget(d->pdfEditTextFormatFamilyCombo);

    // Linha 2: tamanho da fonte + cor do texto.
    auto *sizeRow = new QHBoxLayout;
    sizeRow->setSpacing(6);
    d->pdfEditTextFormatSizeSpin = new QDoubleSpinBox(panel);
    d->pdfEditTextFormatSizeSpin->setRange(4.0, 240.0);
    d->pdfEditTextFormatSizeSpin->setDecimals(1);
    d->pdfEditTextFormatSizeSpin->setSingleStep(1.0);
    d->pdfEditTextFormatSizeSpin->setSuffix(i18n(" pt"));
    d->pdfEditTextFormatSizeSpin->setToolTip(i18n("Tamanho da fonte"));
    sizeRow->addWidget(d->pdfEditTextFormatSizeSpin, 2);

    d->pdfEditTextFormatColorButton = new QToolButton(panel);
    d->pdfEditTextFormatColorButton->setToolTip(i18n("Cor do texto"));
    d->pdfEditTextFormatColorButton->setAutoRaise(true);
    d->pdfEditTextFormatColorButton->setFixedSize(QSize(34, 28));
    sizeRow->addWidget(d->pdfEditTextFormatColorButton, 0);
    outer->addLayout(sizeRow);

    // Linha 3: B I U S Tˢ Tₛ.
    auto *styleRow = new QHBoxLayout;
    styleRow->setSpacing(3);
    d->pdfEditTextFormatBoldButton = makeStyleToggle(i18nc("@action:button bold", "B"), i18n("Negrito"));
    { QFont f = d->pdfEditTextFormatBoldButton->font(); f.setBold(true); d->pdfEditTextFormatBoldButton->setFont(f); }
    styleRow->addWidget(d->pdfEditTextFormatBoldButton);

    d->pdfEditTextFormatItalicButton = makeStyleToggle(i18nc("@action:button italic", "I"), i18n("Itálico"));
    { QFont f = d->pdfEditTextFormatItalicButton->font(); f.setItalic(true); d->pdfEditTextFormatItalicButton->setFont(f); }
    styleRow->addWidget(d->pdfEditTextFormatItalicButton);

    d->pdfEditTextFormatUnderlineButton = makeStyleToggle(i18nc("@action:button underline", "U"), i18n("Sublinhado"));
    { QFont f = d->pdfEditTextFormatUnderlineButton->font(); f.setUnderline(true); d->pdfEditTextFormatUnderlineButton->setFont(f); }
    styleRow->addWidget(d->pdfEditTextFormatUnderlineButton);

    d->pdfEditTextFormatStrikeButton = makeStyleToggle(i18nc("@action:button strikethrough", "S"), i18n("Tachado"));
    { QFont f = d->pdfEditTextFormatStrikeButton->font(); f.setStrikeOut(true); d->pdfEditTextFormatStrikeButton->setFont(f); }
    styleRow->addWidget(d->pdfEditTextFormatStrikeButton);

    auto *superBtn = makeIconButton(QStringLiteral("format-text-superscript"), QStringLiteral("T¹"), i18n("Sobrescrito"), true);
    markPlaceholder(superBtn);
    styleRow->addWidget(superBtn);

    auto *subBtn = makeIconButton(QStringLiteral("format-text-subscript"), QStringLiteral("T₁"), i18n("Subscrito"), true);
    markPlaceholder(subBtn);
    styleRow->addWidget(subBtn);
    styleRow->addStretch(1);
    outer->addLayout(styleRow);

    // Linha 4: alinhamento + recuo.
    auto *alignRow = new QHBoxLayout;
    alignRow->setSpacing(3);
    auto addPlaceholderIconBtn = [&](const QString &iconName, const QString &fallback, const QString &tooltip, bool checkable) {
        auto *btn = makeIconButton(iconName, fallback, tooltip, checkable);
        markPlaceholder(btn);
        return btn;
    };
    alignRow->addWidget(addPlaceholderIconBtn(QStringLiteral("format-justify-left"), QStringLiteral("⫷"), i18n("Alinhar à esquerda"), true));
    alignRow->addWidget(addPlaceholderIconBtn(QStringLiteral("format-justify-center"), QStringLiteral("≡"), i18n("Centralizar"), true));
    alignRow->addWidget(addPlaceholderIconBtn(QStringLiteral("format-justify-right"), QStringLiteral("⫸"), i18n("Alinhar à direita"), true));
    alignRow->addWidget(addPlaceholderIconBtn(QStringLiteral("format-justify-fill"), QStringLiteral("☰"), i18n("Justificar"), true));
    alignRow->addWidget(addPlaceholderIconBtn(QStringLiteral("format-indent-less"), QStringLiteral("⇤"), i18n("Diminuir recuo"), false));
    alignRow->addWidget(addPlaceholderIconBtn(QStringLiteral("format-indent-more"), QStringLiteral("⇥"), i18n("Aumentar recuo"), false));
    alignRow->addStretch(1);
    outer->addLayout(alignRow);

    // Linha 5: listas + espaçamento entre caracteres.
    auto *listRow = new QHBoxLayout;
    listRow->setSpacing(3);
    auto *bulletBtn = makeIconButton(QStringLiteral("format-list-unordered"), QStringLiteral("•"), i18n("Lista com marcadores"), false);
    markPlaceholder(bulletBtn);
    listRow->addWidget(bulletBtn);

    auto *numberedBtn = makeIconButton(QStringLiteral("format-list-ordered"), QStringLiteral("1."), i18n("Lista numerada"), false);
    markPlaceholder(numberedBtn);
    listRow->addWidget(numberedBtn);

    listRow->addStretch(1);

    auto *letterBtn = makeIconButton(QStringLiteral("format-text-spacing"), QStringLiteral("T↔"), i18n("Espaçamento entre caracteres"), false);
    markPlaceholder(letterBtn);
    listRow->addWidget(letterBtn);
    outer->addLayout(listRow);

    // Linha 6: line spacing + paragraph after spacing.
    auto *spacingRow = new QHBoxLayout;
    spacingRow->setSpacing(4);
    spacingRow->addWidget(makeIconLabel(QStringLiteral("format-line-spacing-double"), QStringLiteral("☰"), i18n("Espaçamento entre linhas")));
    spacingRow->addWidget(makePlaceholderSpin(i18n("Espaçamento entre linhas")), 1);
    spacingRow->addSpacing(6);
    spacingRow->addWidget(makeIconLabel(QStringLiteral("format-line-spacing-triple"), QStringLiteral("⤓"), i18n("Espaçamento após parágrafo")));
    spacingRow->addWidget(makePlaceholderSpin(i18n("Espaçamento após parágrafo")), 1);
    outer->addLayout(spacingRow);

    // Linha 7: escala horizontal + espaçamento antes do parágrafo.
    auto *spacingRow2 = new QHBoxLayout;
    spacingRow2->setSpacing(4);
    spacingRow2->addWidget(makeIconLabel(QStringLiteral("format-text-spacing"), QStringLiteral("⇔"), i18n("Escala horizontal")));
    auto *scaleCombo = new QComboBox(panel);
    scaleCombo->addItems({QStringLiteral("80%"), QStringLiteral("90%"), QStringLiteral("100%"), QStringLiteral("110%"), QStringLiteral("120%")});
    scaleCombo->setCurrentText(QStringLiteral("100%"));
    scaleCombo->setToolTip(i18n("Escala horizontal do texto"));
    markPlaceholder(scaleCombo);
    spacingRow2->addWidget(scaleCombo, 1);
    spacingRow2->addSpacing(6);
    spacingRow2->addWidget(makeIconLabel(QStringLiteral("format-line-spacing"), QStringLiteral("⤑"), i18n("Espaçamento antes do parágrafo")));
    spacingRow2->addWidget(makePlaceholderSpin(i18n("Espaçamento antes do parágrafo")), 1);
    outer->addLayout(spacingRow2);

    // Linha 8: recuo da primeira linha.
    auto *marginRow = new QHBoxLayout;
    marginRow->setSpacing(4);
    marginRow->addWidget(makeIconLabel(QStringLiteral("format-indent-more"), QStringLiteral("⇥"), i18n("Recuo da primeira linha")));
    marginRow->addWidget(makePlaceholderSpin(i18n("Recuo da primeira linha")), 1);
    marginRow->addStretch(2);
    outer->addLayout(marginRow);

    outer->addStretch(1);

    auto connectPanelChange = [this](auto *sender, auto signal) {
        connect(sender, signal, this, [this] { applyPdfEditTextFormatPanelChanges(); });
    };
    connectPanelChange(d->pdfEditTextFormatFamilyCombo, &QFontComboBox::currentFontChanged);
    connectPanelChange(d->pdfEditTextFormatSizeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged));
    connectPanelChange(d->pdfEditTextFormatBoldButton, &QToolButton::toggled);
    connectPanelChange(d->pdfEditTextFormatItalicButton, &QToolButton::toggled);
    connectPanelChange(d->pdfEditTextFormatUnderlineButton, &QToolButton::toggled);
    connectPanelChange(d->pdfEditTextFormatStrikeButton, &QToolButton::toggled);
    connect(d->pdfEditTextFormatColorButton, &QToolButton::clicked, this, &PageView::choosePdfEditTextFormatPanelColor);

    d->pdfEditTextFormatPanel = panel;
    d->pdfEditTextFormatPanelToggleButton = toggleButton;
    panel->hide();
    toggleButton->hide();
}

void PageView::syncPdfEditTextFormatPanel()
{
    ensurePdfEditTextFormatPanel();
    const PdfEditItem *item = d->pdfEditInlineTextItemId ? d->pdfEditModel.itemById(d->pdfEditInlineTextItemId) : d->pdfEditModel.selectedItem();
    const bool useItem = item && item->canEditText() && item->type == PdfEditItem::Type::TextBox;

    const QString family = useItem ? item->fontFamily : d->pdfEditDefaultTextFontFamily;
    const int weight = useItem ? item->fontWeight : d->pdfEditDefaultTextFontWeight;
    const bool italic = useItem ? item->fontItalic : d->pdfEditDefaultTextFontItalic;
    const bool underline = useItem ? item->fontUnderline : d->pdfEditDefaultTextFontUnderline;
    const bool strikeOut = useItem ? item->fontStrikeOut : d->pdfEditDefaultTextFontStrikeOut;
    const double fontSize = useItem ? item->fontSize : d->pdfEditDefaultTextFontSize;
    const QColor textColor = useItem ? item->strokeColor : d->pdfEditDefaultTextColor;

    d->pdfEditTextFormatPanelUpdating = true;
    const QSignalBlocker familyBlocker(d->pdfEditTextFormatFamilyCombo);
    const QSignalBlocker sizeBlocker(d->pdfEditTextFormatSizeSpin);
    const QSignalBlocker boldBlocker(d->pdfEditTextFormatBoldButton);
    const QSignalBlocker italicBlocker(d->pdfEditTextFormatItalicButton);
    const QSignalBlocker underlineBlocker(d->pdfEditTextFormatUnderlineButton);
    const QSignalBlocker strikeBlocker(d->pdfEditTextFormatStrikeButton);
    d->pdfEditTextFormatFamilyCombo->setCurrentFont(QFont(family));
    d->pdfEditTextFormatSizeSpin->setValue(fontSize > 0.0 ? fontSize : 18.0);
    d->pdfEditTextFormatBoldButton->setChecked(weight >= QFont::Bold);
    d->pdfEditTextFormatItalicButton->setChecked(italic);
    d->pdfEditTextFormatUnderlineButton->setChecked(underline);
    d->pdfEditTextFormatStrikeButton->setChecked(strikeOut);
    d->pdfEditTextFormatPanelUpdating = false;

    const QString colorCss = textColor.isValid() ? textColor.name(QColor::HexRgb) : QStringLiteral("#000000");
    // Swatch chip estilo Foxit: bloco da cor com borda discreta.
    d->pdfEditTextFormatColorButton->setStyleSheet(QStringLiteral(
        "QToolButton { background-color: %1; border: 1px solid palette(mid); border-radius: 3px; padding: 0; }"
        "QToolButton:hover { border: 1px solid palette(highlight); }"
    ).arg(colorCss));
}

void PageView::applyPdfEditTextFormatPanelChanges()
{
    if (d->pdfEditTextFormatPanelUpdating || !d->pdfEditTextFormatPanel || !d->pdfEditMode) {
        return;
    }

    const QString family = d->pdfEditTextFormatFamilyCombo->currentFont().family();
    const int weight = d->pdfEditTextFormatBoldButton->isChecked() ? QFont::Bold : QFont::Normal;
    const bool italic = d->pdfEditTextFormatItalicButton->isChecked();
    const bool underline = d->pdfEditTextFormatUnderlineButton->isChecked();
    const bool strikeOut = d->pdfEditTextFormatStrikeButton->isChecked();
    const double fontSize = d->pdfEditTextFormatSizeSpin->value();

    d->pdfEditDefaultTextFontFamily = family;
    d->pdfEditDefaultTextFontStyleName.clear();
    d->pdfEditDefaultTextFontWeight = weight;
    d->pdfEditDefaultTextFontItalic = italic;
    d->pdfEditDefaultTextFontUnderline = underline;
    d->pdfEditDefaultTextFontStrikeOut = strikeOut;
    d->pdfEditDefaultTextFontSize = fontSize;

    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    if (selectedItem && selectedItem->canEditText() && selectedItem->type == PdfEditItem::Type::TextBox) {
        if (d->pdfEditModel.setSelectedFont(family, QString(), weight, italic, underline, strikeOut, fontSize)) {
            updatePdfEditInlineTextFont();
            updatePdfEditActions();
            viewport()->update();
        }
    }
}

void PageView::choosePdfEditTextFormatPanelColor()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    const QColor initialColor = selectedItem && selectedItem->type == PdfEditItem::Type::TextBox ? selectedItem->strokeColor : d->pdfEditDefaultTextColor;
    const QColor color = QColorDialog::getColor(initialColor, window(), i18n("Cor do texto"), QColorDialog::ShowAlphaChannel);
    if (!color.isValid()) {
        return;
    }

    d->pdfEditDefaultTextColor = color;
    if (selectedItem && selectedItem->canEditText() && selectedItem->type == PdfEditItem::Type::TextBox) {
        d->pdfEditModel.setSelectedStrokeColor(color);
        updatePdfEditInlineTextFont();
        updatePdfEditActions();
        viewport()->update();
    } else {
        syncPdfEditTextFormatPanel();
    }
}

void PageView::updatePdfEditFloatingWidgets()
{
    if (d->pdfEditInlineTextEdit) {
        const PdfEditItem *item = d->pdfEditModel.itemById(d->pdfEditInlineTextItemId);
        const PageViewItem *pageItem = item ? d->items.value(item->page - 1, nullptr) : nullptr;
        if (!d->pdfEditMode || !item || !pageItem || !pageItem->isVisible()) {
            d->pdfEditInlineTextEdit->hide();
        } else {
            QRect editorRect = pdfEditItemRectOnPage(pageItem, item->normalizedRect()).translated(-contentAreaPosition()).toAlignedRect().adjusted(2, 2, -2, -2);
            editorRect = editorRect.intersected(viewport()->rect().adjusted(4, 4, -4, -4));
            editorRect.setWidth(qMax(editorRect.width(), 120));
            editorRect.setHeight(qMax(editorRect.height(), 48));
            d->pdfEditInlineTextEdit->setGeometry(editorRect);
            d->pdfEditInlineTextEdit->show();
        }
    }

    int nextPanelTop = 12;
    int formatPanelRightInset = 0;
    ensurePdfEditTextFormatPanel();
    if (d->pdfEditTextFormatPanel) {
        const PdfEditItem *textPanelItem = d->pdfEditInlineTextItemId ? d->pdfEditModel.itemById(d->pdfEditInlineTextItemId) : d->pdfEditModel.selectedItem();
        const bool panelWanted = d->pdfEditMode && textPanelItem && textPanelItem->canEditText() && textPanelItem->type == PdfEditItem::Type::TextBox;
        const int panelWidth = qBound(300, viewport()->width() / 4, 360);
        const int toggleWidth = d->pdfEditTextFormatPanelToggleButton ? d->pdfEditTextFormatPanelToggleButton->width() : 22;
        const int panelLeft = viewport()->width() - panelWidth;
        d->pdfEditTextFormatPanel->setVisible(panelWanted && !d->pdfEditTextFormatPanelCollapsed);
        if (d->pdfEditTextFormatPanelToggleButton) {
            d->pdfEditTextFormatPanelToggleButton->setVisible(panelWanted);
            d->pdfEditTextFormatPanelToggleButton->setText(d->pdfEditTextFormatPanelCollapsed ? QStringLiteral("‹") : QStringLiteral("›"));
            d->pdfEditTextFormatPanelToggleButton->setToolTip(d->pdfEditTextFormatPanelCollapsed ? i18n("Mostrar painel de formatação") : i18n("Ocultar painel de formatação"));
            const int toggleX = d->pdfEditTextFormatPanelCollapsed ? viewport()->width() - toggleWidth : qMax(0, panelLeft - toggleWidth);
            d->pdfEditTextFormatPanelToggleButton->setGeometry(toggleX, qMax(24, viewport()->height() / 2 - 29), toggleWidth, 58);
            d->pdfEditTextFormatPanelToggleButton->raise();
        }
        if (panelWanted && !d->pdfEditTextFormatPanelCollapsed) {
            syncPdfEditTextFormatPanel();
            d->pdfEditTextFormatPanel->setFixedWidth(panelWidth);
            d->pdfEditTextFormatPanel->setGeometry(panelLeft, 0, panelWidth, viewport()->height());
            d->pdfEditTextFormatPanel->raise();
            if (d->pdfEditTextFormatPanelToggleButton) {
                d->pdfEditTextFormatPanelToggleButton->raise();
            }
            formatPanelRightInset = panelWidth;
            nextPanelTop = 12;
        }
    }

    if (d->pdfEditPendingPanel) {
        const bool panelWanted = d->pdfEditMode && d->pdfEditPendingAction && d->pdfEditPendingAction->isChecked() && hasPendingPdfEditOperations();
        d->pdfEditPendingPanel->setVisible(panelWanted);
        if (panelWanted) {
            const QStringList descriptions = d->pdfEditModel.pendingOperationDescriptions();
            QStringList visibleDescriptions = descriptions.mid(0, 18);
            if (descriptions.size() > visibleDescriptions.size()) {
                visibleDescriptions.append(i18np("… e mais 1 operação", "… e mais %1 operações", descriptions.size() - visibleDescriptions.size()));
            }
            d->pdfEditPendingLabel->setText(visibleDescriptions.join(QLatin1Char('\n')));
            const int availableWidth = qMax(120, viewport()->width() - formatPanelRightInset);
            const int panelWidth = qBound(240, availableWidth - 24, 380);
            d->pdfEditPendingPanel->setFixedWidth(panelWidth);
            d->pdfEditPendingPanel->adjustSize();
            const int panelHeight = qMin(d->pdfEditPendingPanel->sizeHint().height(), qMax(120, viewport()->height() - 24));
            d->pdfEditPendingPanel->setGeometry(availableWidth - panelWidth - 12, nextPanelTop, panelWidth, panelHeight);
            nextPanelTop += panelHeight + 8;
        }
    }

    if (d->pdfEditDiagnosticsPanel) {
        const bool panelWanted = d->pdfEditMode && d->pdfEditDiagnosticsAction && d->pdfEditDiagnosticsAction->isChecked();
        d->pdfEditDiagnosticsPanel->setVisible(panelWanted);
        if (panelWanted) {
            d->pdfEditDiagnosticsLabel->setText(pdfEditDiagnosticsText());
            const int availableWidth = qMax(120, viewport()->width() - formatPanelRightInset);
            const int panelWidth = qBound(320, availableWidth - 24, 520);
            d->pdfEditDiagnosticsPanel->setFixedWidth(panelWidth);
            d->pdfEditDiagnosticsPanel->adjustSize();
            const int panelHeight = qMin(d->pdfEditDiagnosticsPanel->sizeHint().height(), qMax(140, viewport()->height() - nextPanelTop - 12));
            d->pdfEditDiagnosticsPanel->setGeometry(availableWidth - panelWidth - 12, nextPanelTop, panelWidth, panelHeight);
        }
    }
}

void PageView::startPdfEditInlineTextEdit(int itemId, bool selectAllText, bool newItem)
{
    finishPdfEditInlineTextEdit(true);

    const PdfEditItem *item = d->pdfEditModel.itemById(itemId);
    if (!item || !item->canEditText()) {
        return;
    }

    d->pdfEditInlineTextItemId = itemId;
    d->pdfEditInlineOriginalText = item->text;
    d->pdfEditInlineNewItem = newItem;

    auto *editor = new QTextEdit(viewport());
    editor->setAcceptRichText(false);
    editor->setFrameShape(QFrame::NoFrame);
    editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    editor->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    editor->setTabChangesFocus(true);
    editor->setContentsMargins(0, 0, 0, 0);
    if (editor->document()) {
        editor->document()->setDocumentMargin(0);
    }
    editor->setAttribute(Qt::WA_TranslucentBackground, true);
    editor->setAutoFillBackground(false);
    if (editor->viewport()) {
        editor->viewport()->setAttribute(Qt::WA_TranslucentBackground, true);
        editor->viewport()->setAutoFillBackground(false);
    }
    editor->setStyleSheet(QStringLiteral("QTextEdit { padding: 0px; border: 1px dashed #2a78c7; background: transparent; } QTextEdit > QWidget { background: transparent; }"));
    const PageViewItem *pageItem = d->items.value(item->page - 1, nullptr);
    applyPdfEditInlineTextFont(editor, *item, pageItem, this);
    editor->setPlainText(item->text);
    applyPdfEditInlineTextFont(editor, *item, pageItem, this);
    QPalette editorPalette = editor->palette();
    editorPalette.setColor(QPalette::Text, item->strokeColor);
    editorPalette.setColor(QPalette::Base, Qt::transparent);
    editorPalette.setColor(QPalette::Window, Qt::transparent);
    editor->setPalette(editorPalette);
    editor->installEventFilter(this);
    d->pdfEditInlineTextEdit = editor;
    updatePdfEditFloatingWidgets();
    editor->setFocus(Qt::OtherFocusReason);
    if (selectAllText) {
        editor->selectAll();
    }
}

void PageView::finishPdfEditInlineTextEdit(bool accept)
{
    if (!d->pdfEditInlineTextEdit) {
        return;
    }

    QPointer<QTextEdit> editor = d->pdfEditInlineTextEdit;
    const int itemId = d->pdfEditInlineTextItemId;
    const QString originalText = d->pdfEditInlineOriginalText;
    const bool newItem = d->pdfEditInlineNewItem;
    const QString editedText = editor->toPlainText();

    editor->removeEventFilter(this);
    editor->hide();
    editor->deleteLater();
    d->pdfEditInlineTextEdit = nullptr;
    d->pdfEditInlineTextItemId = 0;
    d->pdfEditInlineOriginalText.clear();
    d->pdfEditInlineNewItem = false;

    if (!d->pdfEditModel.itemById(itemId)) {
        return;
    }

    const PdfEditItem *currentItem = d->pdfEditModel.itemById(itemId);
    if (!accept || editedText.trimmed().isEmpty()) {
        if (newItem) {
            d->pdfEditModel.removeItem(itemId);
        } else if (accept && editedText.trimmed().isEmpty() && currentItem && currentItem->isImported() && currentItem->canDelete()) {
            d->pdfEditModel.selectItem(itemId);
            d->pdfEditModel.removeSelected();
        } else if (!originalText.trimmed().isEmpty() && originalText != editedText) {
            d->pdfEditModel.setItemText(itemId, originalText);
        }
    } else if (editedText != originalText) {
        d->pdfEditModel.setItemText(itemId, editedText);
    }

    updatePdfEditActions();
    viewport()->update();
}

bool PageView::choosePdfEditTextFont(PdfEditItem *textStyle)
{
    if (!textStyle) {
        return false;
    }

    QFont currentFont = pdfEditQtPreviewFont(*textStyle);
    bool ok = false;
    const QFont chosenFont = QFontDialog::getFont(&ok, currentFont, window(), i18n("Fonte do texto do PDF"));
    if (!ok) {
        return false;
    }

    textStyle->fontFamily = chosenFont.family();
    textStyle->fontStyleName = chosenFont.styleName();
    textStyle->fontWeight = pdfEditNormalizeQtFontWeight(chosenFont.weight());
    textStyle->fontItalic = chosenFont.italic();
    textStyle->fontUnderline = chosenFont.underline();
    textStyle->fontStrikeOut = chosenFont.strikeOut();
    textStyle->fontSize = chosenFont.pointSizeF() > 0.0 ? chosenFont.pointSizeF() : textStyle->fontSize;
    return true;
}

void PageView::updatePdfEditInlineTextFont()
{
    if (!d->pdfEditInlineTextEdit) {
        return;
    }
    const PdfEditItem *item = d->pdfEditModel.itemById(d->pdfEditInlineTextItemId);
    if (!item) {
        return;
    }
    const PageViewItem *pageItem = d->items.value(item->page - 1, nullptr);
    const QTextCursor cursor = d->pdfEditInlineTextEdit->textCursor();
    applyPdfEditInlineTextFont(d->pdfEditInlineTextEdit, *item, pageItem, this);
    d->pdfEditInlineTextEdit->setTextCursor(cursor);
    QPalette editorPalette = d->pdfEditInlineTextEdit->palette();
    editorPalette.setColor(QPalette::Text, item->strokeColor);
    d->pdfEditInlineTextEdit->setPalette(editorPalette);
}

void PageView::addPdfEditItemAt(PageViewItem *pageItem, const QPointF &normalizedPoint)
{
    if (!pageItem) {
        return;
    }

    auto makeRect = [](const QPointF &centerPoint, double width, double height) {
        const double left = qBound(0.0, centerPoint.x(), 1.0 - width);
        const double top = qBound(0.0, centerPoint.y(), 1.0 - height);
        return QRectF(left, top, width, height);
    };

    PdfEditItem item;
    item.page = pageItem->pageNumber() + 1;
    item.viewRotation = pageItem->page() ? static_cast<int>(pageItem->page()->rotation()) * 90 : 0;

    switch (d->pdfEditTool) {
    case PdfEditTool::Text: {
        item.type = PdfEditItem::Type::TextBox;
        const double pageHeightPt = (pageItem->page() && pageItem->page()->height() > 0.0) ? pageItem->page()->height() : 792.0;
        const double pageWidthPt = (pageItem->page() && pageItem->page()->width() > 0.0) ? pageItem->page()->width() : 612.0;
        const double fontPt = d->pdfEditDefaultTextFontSize > 0.0 ? d->pdfEditDefaultTextFontSize : 18.0;
        const double textHeight = qBound(0.025, (fontPt * 1.6) / pageHeightPt, 0.30);
        const double textWidth = qBound(0.18, (fontPt * 0.55 * 22.0) / pageWidthPt, 0.65);
        item.rect = makeRect(normalizedPoint, textWidth, textHeight);
        item.text = i18n("Texto");
        item.fontFamily = d->pdfEditDefaultTextFontFamily;
        item.fontStyleName = d->pdfEditDefaultTextFontStyleName;
        item.fontWeight = d->pdfEditDefaultTextFontWeight;
        item.fontItalic = d->pdfEditDefaultTextFontItalic;
        item.fontUnderline = d->pdfEditDefaultTextFontUnderline;
        item.fontStrikeOut = d->pdfEditDefaultTextFontStrikeOut;
        item.fontSize = d->pdfEditDefaultTextFontSize;
        item.strokeColor = d->pdfEditDefaultTextColor;
        break;
    }
    case PdfEditTool::Rectangle:
        item.type = PdfEditItem::Type::Shape;
        item.shape = QStringLiteral("rectangle");
        item.rect = makeRect(normalizedPoint, 0.24, 0.12);
        item.strokeColor = QColor(35, 87, 181);
        item.fillColor = QColor(255, 255, 255, 0);
        item.lineWidth = 1.8;
        break;
    case PdfEditTool::Ellipse:
        item.type = PdfEditItem::Type::Shape;
        item.shape = QStringLiteral("ellipse");
        item.rect = makeRect(normalizedPoint, 0.22, 0.12);
        item.strokeColor = QColor(35, 87, 181);
        item.fillColor = QColor(255, 255, 255, 0);
        item.lineWidth = 1.8;
        break;
    case PdfEditTool::Line:
        item.type = PdfEditItem::Type::Shape;
        item.shape = QStringLiteral("line");
        item.rect = makeRect(normalizedPoint, 0.22, 0.10);
        item.strokeColor = QColor(35, 87, 181);
        item.lineWidth = 1.8;
        break;
    case PdfEditTool::Whiteout:
        item.type = PdfEditItem::Type::Whiteout;
        item.rect = makeRect(normalizedPoint, 0.26, 0.08);
        item.fillColor = QColor(Qt::white);
        break;
    case PdfEditTool::Redaction:
        item.type = PdfEditItem::Type::Redaction;
        item.rect = makeRect(normalizedPoint, 0.26, 0.08);
        item.fillColor = QColor(Qt::black);
        displayMessage(i18n("Tarja visual criada. O conteúdo subjacente ainda permanece no arquivo PDF."), QString(), PageViewMessage::Warning);
        break;
    case PdfEditTool::Image: {
        const QString imagePath = QFileDialog::getOpenFileName(window(), i18n("Inserir imagem no PDF"), QString(), i18n("Imagens (%1)", QStringLiteral("*.png *.jpg *.jpeg *.webp *.bmp")));
        if (imagePath.isEmpty()) {
            return;
        }
        item.type = PdfEditItem::Type::Image;
        item.rect = makeRect(normalizedPoint, 0.28, 0.18);
        item.imagePath = imagePath;
        break;
    }
    case PdfEditTool::Select:
        return;
    }

    const int itemId = d->pdfEditModel.addItem(item);
    setPdfEditToolSelect();
    if (d->pdfEditSelectAction) {
        d->pdfEditSelectAction->setChecked(true);
    }
    updatePdfEditActions();
    viewport()->update();
    if (item.type == PdfEditItem::Type::TextBox) {
        startPdfEditInlineTextEdit(itemId, true, true);
    }
}

void PageView::deleteSelectedPdfEditItem()
{
    if (d->pdfEditModel.removeSelected()) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::replaceSelectedPdfEditImage()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    if (!selectedItem || selectedItem->type != PdfEditItem::Type::Image || selectedItem->removed || (!selectedItem->isEditableOverlay() && !selectedItem->canDelete())) {
        return;
    }

    const QString imagePath = QFileDialog::getOpenFileName(window(),
                                                           i18n("Substituir imagem no PDF"),
                                                           QString(),
                                                           i18n("Imagens (%1)", QStringLiteral("*.png *.jpg *.jpeg *.webp *.bmp")));
    if (imagePath.isEmpty()) {
        return;
    }

    if (d->pdfEditModel.replaceSelectedImage(imagePath)) {
        displayMessage(i18n("Imagem substituída. A alteração será gravada ao aplicar as edições do PDF."));
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::duplicateSelectedPdfEditItem()
{
    if (d->pdfEditModel.duplicateSelected()) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::selectAllPdfEditItems()
{
    if (d->pdfEditModel.selectAll()) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::copySelectedPdfEditItems()
{
    if (!d->pdfEditModel.hasEditableOverlaySelection()) {
        return;
    }

    const QJsonObject payload = d->pdfEditModel.selectedItemsJson();
    const QJsonArray items = payload.value(QStringLiteral("items")).toArray();
    if (items.isEmpty()) {
        return;
    }

    const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    auto makeMimeData = [json]() {
        auto *mimeData = new QMimeData;
        mimeData->setData(QLatin1String(kPdfEditClipboardMimeType), json);
        mimeData->setText(QString::fromUtf8(json));
        return mimeData;
    };

    QClipboard *clipboard = QApplication::clipboard();
    clipboard->setMimeData(makeMimeData(), QClipboard::Clipboard);
    if (clipboard->supportsSelection()) {
        clipboard->setMimeData(makeMimeData(), QClipboard::Selection);
    }
    displayMessage(i18np("Overlay de edição copiado.", "%1 overlays de edição copiados.", items.size()));
    updatePdfEditActions();
}

bool PageView::pdfEditClipboardHasOverlays() const
{
    const QClipboard *clipboard = QApplication::clipboard();
    const QMimeData *mimeData = clipboard ? clipboard->mimeData(QClipboard::Clipboard) : nullptr;
    if (!mimeData) {
        return false;
    }
    if (mimeData->hasFormat(QLatin1String(kPdfEditClipboardMimeType))) {
        return true;
    }
    if (!mimeData->hasText()) {
        return false;
    }

    const QJsonDocument document = QJsonDocument::fromJson(mimeData->text().trimmed().toUtf8());
    if (!document.isObject()) {
        return false;
    }
    const QJsonObject payload = document.object();
    return payload.value(QStringLiteral("source")).toString() == QLatin1String("okular-pdf-edit-overlay-clipboard") && payload.value(QStringLiteral("items")).isArray();
}

bool PageView::pdfEditPasteTarget(int *pageNumber, QPointF *normalizedPoint)
{
    if (!d->document || !d->document->isOpened() || d->document->pages() < 1) {
        return false;
    }

    const QPoint cursorInViewport = viewport()->mapFromGlobal(QCursor::pos());
    if (viewport()->rect().contains(cursorInViewport)) {
        const QPoint contentPoint = contentAreaPosition() + cursorInViewport;
        PageViewItem *pageItem = nullptr;
        QPointF point;
        if (pdfEditNormalizedPointAt(contentPoint, &pageItem, &point) && pageItem) {
            if (pageNumber) {
                *pageNumber = pageItem->pageNumber() + 1;
            }
            if (normalizedPoint) {
                *normalizedPoint = point;
            }
            return true;
        }
    }

    const int currentPage = qBound(1, static_cast<int>(d->document->currentPage()) + 1, static_cast<int>(d->document->pages()));
    if (pageNumber) {
        *pageNumber = currentPage;
    }
    if (normalizedPoint) {
        *normalizedPoint = QPointF(0.08, 0.08);
    }
    return true;
}

void PageView::pastePdfEditItems()
{
    const QClipboard *clipboard = QApplication::clipboard();
    const QMimeData *mimeData = clipboard ? clipboard->mimeData(QClipboard::Clipboard) : nullptr;
    if (!mimeData) {
        return;
    }

    QByteArray json;
    if (mimeData->hasFormat(QLatin1String(kPdfEditClipboardMimeType))) {
        json = mimeData->data(QLatin1String(kPdfEditClipboardMimeType));
    } else if (mimeData->hasText()) {
        json = mimeData->text().trimmed().toUtf8();
    }

    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isObject()) {
        displayMessage(i18n("A área de transferência não contém overlays de edição do Okular."), QString(), PageViewMessage::Warning);
        return;
    }

    const QJsonObject payload = document.object();
    if (!payload.value(QStringLiteral("items")).isArray()) {
        displayMessage(i18n("A área de transferência não contém overlays de edição do Okular."), QString(), PageViewMessage::Warning);
        return;
    }

    int targetPage = 1;
    QPointF targetPoint(0.08, 0.08);
    if (!pdfEditPasteTarget(&targetPage, &targetPoint)) {
        return;
    }

    if (d->pdfEditModel.pasteItemsFromJson(payload, targetPage, targetPoint)) {
        const int itemCount = payload.value(QStringLiteral("items")).toArray().size();
        updatePdfEditActions();
        viewport()->update();
        displayMessage(itemCount == 1 ? i18n("Overlay colado na página %1.", targetPage) : i18n("%1 overlays colados na página %2.", itemCount, targetPage));
    }
}

void PageView::showPdfEditPendingOperations()
{
    const QStringList descriptions = d->pdfEditModel.pendingOperationDescriptions();
    if (descriptions.isEmpty()) {
        displayMessage(i18n("Não há operações de edição pendentes."), QString(), PageViewMessage::Info);
        return;
    }

    togglePdfEditPendingPanel();
}

void PageView::showPdfEditDiagnostics()
{
    togglePdfEditDiagnosticsPanel();
}

QString PageView::pdfEditDiagnosticsText() const
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!d->pdfEditDiagnosticsCachedText.isEmpty() && d->pdfEditDiagnosticsCachedAt.isValid() && d->pdfEditDiagnosticsCachedAt.msecsTo(now) < 2000) {
        return d->pdfEditDiagnosticsCachedText;
    }

    QStringList lines;
    const QStringList descriptions = d->pdfEditModel.pendingOperationDescriptions();
    lines << i18n("Operações pendentes: %1", descriptions.size());

    QJsonObject operations = pdfEditOperationsWithPreviewTextMetrics(d->pdfEditModel.operationsJson(), d->items, this);
    const QJsonArray operationArray = operations.value(QStringLiteral("operations")).toArray();
    if (!operationArray.isEmpty()) {
        QStringList opLines;
        for (int index = 0; index < operationArray.size() && index < 10; ++index) {
            const QJsonObject operation = operationArray.at(index).toObject();
            opLines << QStringLiteral("%1/%2 p.%3 %4 [%5]")
                           .arg(index + 1)
                           .arg(operationArray.size())
                           .arg(operation.value(QStringLiteral("page")).toInt())
                           .arg(operation.value(QStringLiteral("type")).toString())
                           .arg(pdfEditFallbackKindForOperation(operation));
        }
        if (operationArray.size() > opLines.size()) {
            opLines << i18np("… e mais 1 operação", "… e mais %1 operações", operationArray.size() - opLines.size());
        }
        lines << QStringLiteral("") << opLines;
    }

    QJsonObject helperInfo;
    QString errorText;
    if (d->pdfEditController.helperInfo(&helperInfo, &errorText)) {
        const QJsonObject protocol = helperInfo.value(QStringLiteral("protocol")).toObject();
        lines << QStringLiteral("")
              << i18n("Helper: %1", helperInfo.value(QStringLiteral("helperVersion")).toString(QStringLiteral("desconhecido")))
              << i18n("Schema: v%1", protocol.value(QStringLiteral("currentVersion")).toInt(1));

        const QJsonObject cache = helperInfo.value(QStringLiteral("cache")).toObject();
        lines << i18n("Cache: %1 total; fontes %2; previews %3",
                      pdfEditFormatBytes(static_cast<qint64>(cache.value(QStringLiteral("bytes")).toDouble())),
                      pdfEditFormatBytes(static_cast<qint64>(cache.value(QStringLiteral("fontsBytes")).toDouble())),
                      pdfEditFormatBytes(static_cast<qint64>(cache.value(QStringLiteral("previewsBytes")).toDouble())));

        const QJsonObject telemetry = helperInfo.value(QStringLiteral("telemetry")).toObject();
        const QJsonObject lastEvent = telemetry.value(QStringLiteral("lastEvent")).toObject();
        if (!lastEvent.isEmpty()) {
            lines << i18n("Última operação: %1 p.%2 em %3 ms [%4]",
                          lastEvent.value(QStringLiteral("op_type")).toString(QStringLiteral("desconhecida")),
                          lastEvent.value(QStringLiteral("page")).toVariant().toString(),
                          lastEvent.value(QStringLiteral("ms")).toDouble(),
                          lastEvent.value(QStringLiteral("fallback_kind")).toString(QStringLiteral("sem fallback")));
        } else {
            lines << i18n("Última operação: sem registro local");
        }
        lines << i18n("Telemetria local: %1", telemetry.value(QStringLiteral("enabled")).toBool(false) ? i18n("ativa") : i18n("inativa"));
    } else {
        lines << QStringLiteral("") << i18n("Helper: diagnóstico indisponível") << errorText;
    }

    d->pdfEditDiagnosticsCachedText = lines.join(QLatin1Char('\n'));
    d->pdfEditDiagnosticsCachedAt = now;
    return d->pdfEditDiagnosticsCachedText;
}

void PageView::editSelectedPdfEditText()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    if (!selectedItem || !selectedItem->canEditText()) {
        return;
    }

    startPdfEditInlineTextEdit(selectedItem->id, false, false);
}

void PageView::editSelectedPdfEditFont()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    const bool textSelected = selectedItem && selectedItem->isEditableOverlay() && selectedItem->type == PdfEditItem::Type::TextBox;
    if (!textSelected && d->pdfEditTool != PdfEditTool::Text) {
        return;
    }

    PdfEditItem textStyle;
    textStyle.type = PdfEditItem::Type::TextBox;
    if (textSelected) {
        textStyle = *selectedItem;
    } else {
        textStyle.fontFamily = d->pdfEditDefaultTextFontFamily;
        textStyle.fontStyleName = d->pdfEditDefaultTextFontStyleName;
        textStyle.fontWeight = d->pdfEditDefaultTextFontWeight;
        textStyle.fontItalic = d->pdfEditDefaultTextFontItalic;
        textStyle.fontUnderline = d->pdfEditDefaultTextFontUnderline;
        textStyle.fontStrikeOut = d->pdfEditDefaultTextFontStrikeOut;
        textStyle.fontSize = d->pdfEditDefaultTextFontSize;
        textStyle.strokeColor = d->pdfEditDefaultTextColor;
    }
    if (!choosePdfEditTextFont(&textStyle)) {
        return;
    }

    d->pdfEditDefaultTextFontFamily = textStyle.fontFamily;
    d->pdfEditDefaultTextFontStyleName = textStyle.fontStyleName;
    d->pdfEditDefaultTextFontWeight = textStyle.fontWeight;
    d->pdfEditDefaultTextFontItalic = textStyle.fontItalic;
    d->pdfEditDefaultTextFontUnderline = textStyle.fontUnderline;
    d->pdfEditDefaultTextFontStrikeOut = textStyle.fontStrikeOut;
    d->pdfEditDefaultTextFontSize = textStyle.fontSize;

    if (textSelected) {
        if (d->pdfEditModel.setSelectedFont(textStyle.fontFamily,
                                            textStyle.fontStyleName,
                                            textStyle.fontWeight,
                                            textStyle.fontItalic,
                                            textStyle.fontUnderline,
                                            textStyle.fontStrikeOut,
                                            textStyle.fontSize)) {
            updatePdfEditInlineTextFont();
            updatePdfEditActions();
            viewport()->update();
        }
    } else {
        displayMessage(i18n("Fonte padrão de novas caixas de texto: %1, %2 pt.", textStyle.fontFamily, QLocale().toString(textStyle.fontSize, 'f', 1)));
        updatePdfEditActions();
    }
}

void PageView::adjustPdfEditFontSize(double delta)
{
    if (!d->pdfEditMode || qFuzzyIsNull(delta)) {
        return;
    }

    auto clampSize = [](double size) {
        return qBound(4.0, size, 144.0);
    };

    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    const bool overlayTextSelected = selectedItem && selectedItem->isEditableOverlay() && selectedItem->type == PdfEditItem::Type::TextBox;

    if (overlayTextSelected) {
        const double newSize = clampSize(selectedItem->fontSize + delta);
        if (qFuzzyCompare(newSize, selectedItem->fontSize)) {
            return;
        }
        if (d->pdfEditModel.setSelectedFont(selectedItem->fontFamily,
                                            selectedItem->fontStyleName,
                                            selectedItem->fontWeight,
                                            selectedItem->fontItalic,
                                            selectedItem->fontUnderline,
                                            selectedItem->fontStrikeOut,
                                            newSize)) {
            d->pdfEditDefaultTextFontSize = newSize;
            updatePdfEditInlineTextFont();
            updatePdfEditActions();
            viewport()->update();
            displayMessage(i18n("Tamanho da fonte: %1 pt.", QLocale().toString(newSize, 'f', 1)));
        }
        return;
    }

    if (d->pdfEditTool == PdfEditTool::Text) {
        const double newSize = clampSize(d->pdfEditDefaultTextFontSize + delta);
        if (qFuzzyCompare(newSize, d->pdfEditDefaultTextFontSize)) {
            return;
        }
        d->pdfEditDefaultTextFontSize = newSize;
        updatePdfEditActions();
        displayMessage(i18n("Tamanho padrão para novas caixas: %1 pt.", QLocale().toString(newSize, 'f', 1)));
    }
}

void PageView::increaseSelectedPdfEditFontSize()
{
    adjustPdfEditFontSize(2.0);
}

void PageView::decreaseSelectedPdfEditFontSize()
{
    adjustPdfEditFontSize(-2.0);
}

void PageView::setSelectedPdfEditStrokeColor()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    const bool defaultTextStyle = !selectedItem && d->pdfEditMode && d->pdfEditTool == PdfEditTool::Text;
    const bool editableColorItem = selectedItem && (selectedItem->isEditableOverlay() || selectedItem->isEditableImportedShape());
    if (!editableColorItem && !defaultTextStyle) {
        return;
    }

    const QColor initialColor = selectedItem ? selectedItem->strokeColor : d->pdfEditDefaultTextColor;
    const QColor color = QColorDialog::getColor(initialColor, window(), i18n("Cor de texto ou linha"), QColorDialog::ShowAlphaChannel);
    if (!color.isValid()) {
        return;
    }

    if (defaultTextStyle) {
        d->pdfEditDefaultTextColor = color;
        displayMessage(i18n("Cor padrão de novas caixas de texto atualizada."));
        updatePdfEditActions();
        return;
    }

    if (d->pdfEditModel.setSelectedStrokeColor(color)) {
        if (selectedItem && selectedItem->type == PdfEditItem::Type::TextBox) {
            d->pdfEditDefaultTextColor = color;
            updatePdfEditInlineTextFont();
        }
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::setSelectedPdfEditFillColor()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    if (!selectedItem || (!selectedItem->isEditableOverlay() && !selectedItem->isEditableImportedShape())) {
        return;
    }

    const QColor color = QColorDialog::getColor(selectedItem->fillColor, window(), i18n("Cor de preenchimento"), QColorDialog::ShowAlphaChannel);
    if (color.isValid() && d->pdfEditModel.setSelectedFillColor(color)) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::setSelectedPdfEditLineWidth()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    if (!selectedItem || (!selectedItem->isEditableOverlay() && !selectedItem->isEditableImportedShape())) {
        return;
    }

    bool ok = false;
    const double lineWidth = QInputDialog::getDouble(window(), i18n("Espessura da linha"), i18n("Espessura:"), selectedItem->lineWidth, 0.1, 72.0, 1, &ok);
    if (ok && d->pdfEditModel.setSelectedLineWidth(lineWidth)) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::groupSelectedPdfEditItems()
{
    if (d->pdfEditModel.groupSelected()) {
        displayMessage(i18n("Overlays agrupados."));
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::ungroupSelectedPdfEditItems()
{
    if (d->pdfEditModel.ungroupSelected()) {
        displayMessage(i18n("Agrupamento removido."));
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::saveSelectedPdfEditStylePreset()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    if (!selectedItem || !selectedItem->isEditableOverlay()) {
        return;
    }

    bool ok = false;
    const QString name = QInputDialog::getText(window(), i18n("Salvar preset de estilo"), i18n("Nome do preset:"), QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }

    auto config = KSharedConfig::openConfig();
    KConfigGroup root(config, QStringLiteral("PdfEditStylePresets"));
    QStringList names = root.readEntry(QStringLiteral("Names"), QStringList());
    if (!names.contains(name)) {
        names.append(name);
        names.sort(Qt::CaseInsensitive);
        root.writeEntry(QStringLiteral("Names"), names);
    }

    KConfigGroup preset(config, QStringLiteral("PdfEditStylePreset %1").arg(name));
    preset.writeEntry(QStringLiteral("FontFamily"), selectedItem->fontFamily);
    preset.writeEntry(QStringLiteral("FontStyle"), selectedItem->fontStyleName);
    preset.writeEntry(QStringLiteral("FontWeight"), selectedItem->fontWeight);
    preset.writeEntry(QStringLiteral("FontItalic"), selectedItem->fontItalic);
    preset.writeEntry(QStringLiteral("FontUnderline"), selectedItem->fontUnderline);
    preset.writeEntry(QStringLiteral("FontStrikeOut"), selectedItem->fontStrikeOut);
    preset.writeEntry(QStringLiteral("FontSize"), selectedItem->fontSize);
    preset.writeEntry(QStringLiteral("StrokeColor"), selectedItem->strokeColor.name(QColor::HexArgb));
    preset.writeEntry(QStringLiteral("FillColor"), selectedItem->fillColor.name(QColor::HexArgb));
    preset.writeEntry(QStringLiteral("LineWidth"), selectedItem->lineWidth);
    config->sync();

    rebuildPdfEditStylePresetMenu();
    updatePdfEditActions();
    displayMessage(i18n("Preset de estilo “%1” salvo.", name));
}

void PageView::applyPdfEditStylePreset(const QString &presetName)
{
    const bool textToolActive = d->pdfEditMode && d->pdfEditTool == PdfEditTool::Text;
    if (presetName.trimmed().isEmpty() || (!d->pdfEditModel.hasEditableOverlaySelection() && !textToolActive)) {
        return;
    }

    auto config = KSharedConfig::openConfig();
    const KConfigGroup preset(config, QStringLiteral("PdfEditStylePreset %1").arg(presetName));
    if (!preset.exists()) {
        return;
    }

    PdfEditItem style;
    style.fontFamily = preset.readEntry(QStringLiteral("FontFamily"), QStringLiteral("Helvetica"));
    style.fontStyleName = preset.readEntry(QStringLiteral("FontStyle"), QString());
    style.fontWeight = pdfEditNormalizeQtFontWeight(preset.readEntry(QStringLiteral("FontWeight"), 400));
    style.fontItalic = preset.readEntry(QStringLiteral("FontItalic"), false);
    style.fontUnderline = preset.readEntry(QStringLiteral("FontUnderline"), false);
    style.fontStrikeOut = preset.readEntry(QStringLiteral("FontStrikeOut"), false);
    style.fontSize = preset.readEntry(QStringLiteral("FontSize"), 14.0);
    style.strokeColor = QColor(preset.readEntry(QStringLiteral("StrokeColor"), QStringLiteral("#ff000000")));
    style.fillColor = QColor(preset.readEntry(QStringLiteral("FillColor"), QStringLiteral("#00000000")));
    style.lineWidth = preset.readEntry(QStringLiteral("LineWidth"), 1.5);

    if (!d->pdfEditModel.hasEditableOverlaySelection() && textToolActive) {
        d->pdfEditDefaultTextFontFamily = style.fontFamily;
        d->pdfEditDefaultTextFontStyleName = style.fontStyleName;
        d->pdfEditDefaultTextFontWeight = style.fontWeight;
        d->pdfEditDefaultTextFontItalic = style.fontItalic;
        d->pdfEditDefaultTextFontUnderline = style.fontUnderline;
        d->pdfEditDefaultTextFontStrikeOut = style.fontStrikeOut;
        d->pdfEditDefaultTextFontSize = style.fontSize;
        d->pdfEditDefaultTextColor = style.strokeColor;
        updatePdfEditActions();
        displayMessage(i18n("Preset de estilo “%1” definido para novas caixas de texto.", presetName));
        return;
    }

    if (const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem(); selectedItem && selectedItem->isEditableOverlay() && selectedItem->type == PdfEditItem::Type::TextBox) {
        d->pdfEditDefaultTextFontFamily = style.fontFamily;
        d->pdfEditDefaultTextFontStyleName = style.fontStyleName;
        d->pdfEditDefaultTextFontWeight = style.fontWeight;
        d->pdfEditDefaultTextFontItalic = style.fontItalic;
        d->pdfEditDefaultTextFontUnderline = style.fontUnderline;
        d->pdfEditDefaultTextFontStrikeOut = style.fontStrikeOut;
        d->pdfEditDefaultTextFontSize = style.fontSize;
        d->pdfEditDefaultTextColor = style.strokeColor;
    }
    if (d->pdfEditModel.applyStyleToSelected(style)) {
        updatePdfEditInlineTextFont();
        updatePdfEditActions();
        viewport()->update();
        displayMessage(i18n("Preset de estilo “%1” aplicado.", presetName));
    }
}

void PageView::rebuildPdfEditStylePresetMenu()
{
    if (!d->pdfEditPresetMenu) {
        return;
    }

    d->pdfEditPresetMenu->menu()->clear();
    const KConfigGroup root(KSharedConfig::openConfig(), QStringLiteral("PdfEditStylePresets"));
    const QStringList names = root.readEntry(QStringLiteral("Names"), QStringList());
    for (const QString &name : names) {
        QAction *action = d->pdfEditPresetMenu->menu()->addAction(name);
        connect(action, &QAction::triggered, this, [this, name]() {
            applyPdfEditStylePreset(name);
        });
    }
}

void PageView::togglePdfEditPendingPanel()
{
    if (!d->pdfEditPendingPanel) {
        auto *panel = new QFrame(viewport());
        panel->setObjectName(QStringLiteral("PdfEditPendingPanel"));
        panel->setFrameShape(QFrame::StyledPanel);
        panel->setAutoFillBackground(true);
        panel->setStyleSheet(QStringLiteral("QFrame#PdfEditPendingPanel { background: rgba(250, 250, 250, 235); border: 1px solid rgba(80, 80, 80, 150); border-radius: 4px; }"));
        auto *layout = new QVBoxLayout(panel);
        layout->setContentsMargins(10, 8, 10, 8);
        layout->setSpacing(6);
        auto *title = new QLabel(i18n("Operações pendentes"), panel);
        QFont titleFont = title->font();
        titleFont.setBold(true);
        title->setFont(titleFont);
        d->pdfEditPendingLabel = new QLabel(panel);
        d->pdfEditPendingLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        d->pdfEditPendingLabel->setWordWrap(true);
        auto *closeButton = new QPushButton(i18n("Fechar"), panel);
        connect(closeButton, &QPushButton::clicked, this, [this]() {
            if (d->pdfEditPendingAction) {
                d->pdfEditPendingAction->setChecked(false);
            }
            updatePdfEditFloatingWidgets();
        });
        layout->addWidget(title);
        layout->addWidget(d->pdfEditPendingLabel);
        layout->addWidget(closeButton, 0, Qt::AlignRight);
        d->pdfEditPendingPanel = panel;
    }

    if (d->pdfEditPendingAction) {
        d->pdfEditPendingAction->setChecked(!d->pdfEditPendingPanel->isVisible());
    }
    updatePdfEditFloatingWidgets();
}

void PageView::togglePdfEditDiagnosticsPanel()
{
    if (!d->pdfEditDiagnosticsPanel) {
        auto *panel = new QFrame(viewport());
        panel->setObjectName(QStringLiteral("PdfEditDiagnosticsPanel"));
        panel->setFrameShape(QFrame::StyledPanel);
        panel->setAutoFillBackground(true);
        panel->setStyleSheet(QStringLiteral("QFrame#PdfEditDiagnosticsPanel { background: rgba(248, 250, 252, 238); border: 1px solid rgba(70, 90, 120, 150); border-radius: 4px; }"));
        auto *layout = new QVBoxLayout(panel);
        layout->setContentsMargins(10, 8, 10, 8);
        layout->setSpacing(6);
        auto *title = new QLabel(i18n("Diagnóstico de edição"), panel);
        QFont titleFont = title->font();
        titleFont.setBold(true);
        title->setFont(titleFont);
        d->pdfEditDiagnosticsLabel = new QLabel(panel);
        d->pdfEditDiagnosticsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        d->pdfEditDiagnosticsLabel->setWordWrap(true);
        auto *closeButton = new QPushButton(i18n("Fechar"), panel);
        connect(closeButton, &QPushButton::clicked, this, [this]() {
            if (d->pdfEditDiagnosticsAction) {
                d->pdfEditDiagnosticsAction->setChecked(false);
            }
            updatePdfEditFloatingWidgets();
        });
        layout->addWidget(title);
        layout->addWidget(d->pdfEditDiagnosticsLabel);
        layout->addWidget(closeButton, 0, Qt::AlignRight);
        d->pdfEditDiagnosticsPanel = panel;
    }

    if (d->pdfEditDiagnosticsAction) {
        const bool showPanel = !d->pdfEditDiagnosticsPanel->isVisible();
        if (showPanel) {
            d->pdfEditDiagnosticsCachedText.clear();
            d->pdfEditDiagnosticsCachedAt = QDateTime();
        }
        d->pdfEditDiagnosticsAction->setChecked(showPanel);
    }
    updatePdfEditFloatingWidgets();
}

void PageView::discardAllPdfEditOperations()
{
    finishPdfEditInlineTextEdit(false);
    if (!hasPendingPdfEditOperations()) {
        return;
    }
    d->pdfEditModel.clearPendingOperations();
    if (d->pdfEditPendingAction) {
        d->pdfEditPendingAction->setChecked(false);
    }
    updatePdfEditActions();
    viewport()->update();
    displayMessage(i18n("Operações pendentes descartadas."));
}

void PageView::bringSelectedPdfEditToFront()
{
    if (d->pdfEditModel.bringSelectedToFront()) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::sendSelectedPdfEditToBack()
{
    if (d->pdfEditModel.sendSelectedToBack()) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::undoPdfEdit()
{
    if (d->pdfEditModel.undo()) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::redoPdfEdit()
{
    if (d->pdfEditModel.redo()) {
        updatePdfEditActions();
        viewport()->update();
    }
}

void PageView::convertSelectedImportedPdfEditItemToOverlay()
{
    const PdfEditItem *selectedItem = d->pdfEditModel.selectedItem();
    if (!d->pdfEditMode || !selectedItem || !selectedItem->isImported() || !selectedItem->canDelete()) {
        return;
    }

    const PdfEditItem original = *selectedItem;
    PdfEditItem overlay;
    overlay.page = original.page;
    overlay.rect = original.normalizedRect();
    overlay.opacity = original.opacity;

    const auto writePreviewImage = [this, &original]() -> QString {
        if (original.previewImage.isNull()) {
            return QString();
        }
        const QString cacheDirPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/pdf-edit-imported-overlays");
        QDir cacheDir;
        if (!cacheDir.mkpath(cacheDirPath)) {
            return QString();
        }
        const QString imagePath = cacheDirPath + QLatin1Char('/') + QStringLiteral("converted-%1-%2-%3.png")
                                                              .arg(QString::number(QCoreApplication::applicationPid()), QString::number(QDateTime::currentMSecsSinceEpoch()), QString::number(original.id));
        if (!original.previewImage.save(imagePath, "PNG")) {
            return QString();
        }
        return imagePath;
    };

    if (original.type == PdfEditItem::Type::TextBox && !original.text.trimmed().isEmpty()) {
        overlay.type = PdfEditItem::Type::TextBox;
        overlay.text = original.text;
        overlay.fontFamily = original.fontFamily;
        overlay.fontStyleName = original.fontStyleName;
        overlay.fontWeight = original.fontWeight;
        overlay.fontItalic = original.fontItalic;
        overlay.fontUnderline = original.fontUnderline;
        overlay.fontStrikeOut = original.fontStrikeOut;
        overlay.fontSize = qMax(6.0, original.fontSize);
        overlay.strokeColor = original.strokeColor.isValid() ? original.strokeColor : QColor(Qt::black);
        overlay.fillColor = QColor(Qt::transparent);
    } else if (original.type == PdfEditItem::Type::Shape
               && (original.shape == QLatin1String("rectangle") || original.shape == QLatin1String("ellipse") || original.shape == QLatin1String("line"))) {
        overlay.type = PdfEditItem::Type::Shape;
        overlay.shape = original.shape;
        overlay.strokeColor = original.strokeColor;
        overlay.fillColor = original.fillColor;
        overlay.lineWidth = original.lineWidth;
    } else {
        const QString previewPath = writePreviewImage();
        if (previewPath.isEmpty()) {
            displayMessage(i18n("Não há prévia visual disponível para converter este objeto em overlay."), QString(), PageViewMessage::Warning);
            return;
        }
        overlay.type = PdfEditItem::Type::Image;
        overlay.imagePath = previewPath;
    }

    d->pdfEditModel.beginBatchChange();
    const bool removedOriginal = d->pdfEditModel.removeSelected();
    if (removedOriginal) {
        d->pdfEditModel.addItem(overlay);
    }
    d->pdfEditModel.endBatchChange();

    if (!removedOriginal) {
        return;
    }
    updatePdfEditActions();
    viewport()->update();
    displayMessage(i18n("Objeto original convertido em overlay. Use Salvar para gravar a substituição no PDF."));
}

bool PageView::applyPdfEditOperations()
{
    if (!d->pdfEditModel.isDirty() || !d->pdfEditModel.hasPendingOperations()) {
        return true;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Editar PDF"))) {
        return false;
    }

    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return false;
    }

    displayMessage(i18n("Salvando edições no PDF..."));
    const QList<int> editedImportedPages = d->pdfEditModel.pagesWithPendingImportedEdits();
    QJsonObject operations = pdfEditOperationsWithPreviewTextMetrics(d->pdfEditModel.operationsJson(), d->items, this);
    operations.insert(QStringLiteral("basePdf"), backupPath);
    QString errorText;
    if (!d->pdfEditController.applyOperations(pdfPath, operations, &errorText)) {
        displayMessage(i18n("Não foi possível editar o PDF."), errorText, PageViewMessage::Error);
        return false;
    }

    d->pdfEditModel.markClean();
    for (int pageNumber : editedImportedPages) {
        d->pdfEditInspectedPages.remove(pageNumber);
        d->pdfEditInspectionFailedPages.remove(pageNumber);
    }
    d->pdfEditSnapGuides.clear();
    if (d->pdfEditPendingAction) {
        d->pdfEditPendingAction->setChecked(false);
    }
    updatePdfEditActions();
    if (!editedImportedPages.isEmpty()) {
        inspectVisiblePdfEditObjects();
    }
    viewport()->update();
    displayMessage(i18n("Edições salvas. Os overlays continuam editáveis nesta sessão."));
    Q_EMIT pdfEditPdfMutated(pdfPath, backupPath);
    return true;
}

void PageView::showPdfEditContextMenu(PageViewItem *pageItem, const QPointF &normalizedPoint, const QPoint &globalPos)
{
    if (!pageItem) {
        d->pdfEditModel.clearSelection();
        updatePdfEditActions();
        viewport()->update();
        return;
    }

    const int pageNumber = pageItem->pageNumber() + 1;
    const int itemId = d->pdfEditModel.itemAt(pageNumber, normalizedPoint);
    if (itemId > 0) {
        if (d->pdfEditModel.selectedIds().contains(itemId)) {
            d->pdfEditModel.activateSelectedItem(itemId);
        } else {
            d->pdfEditModel.selectItemOrGroup(itemId);
        }
    } else {
        d->pdfEditModel.clearSelection();
    }
    updatePdfEditActions();
    viewport()->update();

    QMenu menu(this);
    menu.setObjectName(QStringLiteral("PdfEditContextMenu"));
    const PdfEditItem *contextItem = d->pdfEditModel.itemById(itemId);
    const bool editableContextItem = contextItem && contextItem->isEditableOverlay();
    const bool editableTextContextItem = contextItem && contextItem->canEditText();
    const bool editableShapeContextItem = contextItem && contextItem->isEditableImportedShape();
    menu.addAction(new OKMenuTitle(&menu, editableContextItem ? i18n("Item de edição") : (editableTextContextItem ? i18n("Texto original") : (editableShapeContextItem ? i18n("Forma original") : (itemId > 0 ? i18n("Objeto original") : i18n("Página %1", pageNumber))))));
    if (editableTextContextItem && !editableContextItem) {
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditEditTextAction, i18n("Editar texto"), QIcon::fromTheme(QStringLiteral("document-edit")));
    }
    if (editableShapeContextItem && !editableContextItem) {
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditStrokeColorAction, i18n("Cor da linha"), QIcon::fromTheme(QStringLiteral("format-stroke-color")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditFillColorAction, i18n("Preenchimento"), QIcon::fromTheme(QStringLiteral("format-fill-color")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditLineWidthAction, i18n("Espessura da linha"), QIcon::fromTheme(QStringLiteral("format-line-width")));
    }
    if (contextItem && contextItem->isImported() && contextItem->canDelete()) {
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditConvertToOverlayAction, i18n("Converter para overlay"), QIcon::fromTheme(QStringLiteral("object-ungroup")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditDeleteAction, i18n("Excluir objeto original"), QIcon::fromTheme(QStringLiteral("edit-delete")));
    }
    if (editableContextItem) {
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditEditTextAction, i18n("Editar texto"), QIcon::fromTheme(QStringLiteral("document-edit")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditFontAction, i18n("Fonte e tamanho"), QIcon::fromTheme(QStringLiteral("preferences-desktop-font")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditStrokeColorAction, i18n("Cor de texto ou linha"), QIcon::fromTheme(QStringLiteral("format-stroke-color")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditFillColorAction, i18n("Preenchimento"), QIcon::fromTheme(QStringLiteral("format-fill-color")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditLineWidthAction, i18n("Espessura da linha"), QIcon::fromTheme(QStringLiteral("format-line-width")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditSavePresetAction, i18n("Salvar como preset de estilo"), QIcon::fromTheme(QStringLiteral("document-save-as")));
        if (d->pdfEditPresetMenu && !d->pdfEditPresetMenu->menu()->actions().isEmpty()) {
            QMenu *presetMenu = menu.addMenu(QIcon::fromTheme(QStringLiteral("fill-color")), i18n("Aplicar preset"));
            for (QAction *presetAction : d->pdfEditPresetMenu->menu()->actions()) {
                QAction *action = presetMenu->addAction(presetAction->text());
                action->setEnabled(d->pdfEditPresetMenu->isEnabled());
                connect(action, &QAction::triggered, this, [presetAction]() {
                    presetAction->trigger();
                });
            }
        }
        menu.addSeparator();
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditBringFrontAction, i18n("Trazer para a frente"), QIcon::fromTheme(QStringLiteral("object-order-front")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditSendBackAction, i18n("Enviar para o fundo"), QIcon::fromTheme(QStringLiteral("object-order-back")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditGroupAction, i18n("Agrupar"), QIcon::fromTheme(QStringLiteral("object-group")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditUngroupAction, i18n("Desagrupar"), QIcon::fromTheme(QStringLiteral("object-ungroup")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditDuplicateAction, i18n("Duplicar item"), QIcon::fromTheme(QStringLiteral("edit-duplicate")));
        addPageOrganizerProxyMenuAction(&menu, d->pdfEditDeleteAction, i18n("Excluir item"), QIcon::fromTheme(QStringLiteral("edit-delete")));
    }
    menu.addSeparator();
    addPageOrganizerProxyMenuAction(&menu, d->pdfEditSelectAllAction, i18n("Selecionar todos"), QIcon::fromTheme(QStringLiteral("edit-select-all")));
    addPageOrganizerProxyMenuAction(&menu, d->pdfEditCopyAction, i18n("Copiar overlays"), QIcon::fromTheme(QStringLiteral("edit-copy")));
    addPageOrganizerProxyMenuAction(&menu, d->pdfEditPasteAction, i18n("Colar overlays"), QIcon::fromTheme(QStringLiteral("edit-paste")));
    menu.addSeparator();
    addPageOrganizerProxyMenuAction(&menu, d->pdfEditUndoAction, i18n("Desfazer"), QIcon::fromTheme(QStringLiteral("edit-undo")));
    addPageOrganizerProxyMenuAction(&menu, d->pdfEditRedoAction, i18n("Refazer"), QIcon::fromTheme(QStringLiteral("edit-redo")));
    menu.addSeparator();
    addPageOrganizerProxyMenuAction(&menu, d->pdfEditPendingAction, i18n("Listar operações pendentes"), QIcon::fromTheme(QStringLiteral("view-list-text")));
    addPageOrganizerProxyMenuAction(&menu, d->pdfEditDiscardAllAction, i18n("Descartar operações pendentes"), QIcon::fromTheme(QStringLiteral("edit-clear-history")));
    addPageOrganizerProxyMenuAction(&menu, d->pdfEditApplyAction, i18n("Salvar edições no PDF"), QIcon::fromTheme(QStringLiteral("document-save")));
    menu.exec(globalPos);
}

void PageView::enterPageOrganizerMode()
{
    if (!d->document || !d->document->isOpened() || d->document->pages() < 1) {
        displayMessage(i18n("Abra um PDF antes de organizar páginas."), QString(), PageViewMessage::Warning);
        return;
    }

    if (d->pdfEditMode) {
        leavePdfEditMode();
    }

    if (!d->pageOrganizerMode) {
        d->pageOrganizerPreviousViewMode = Okular::Settings::viewMode();
        d->pageOrganizerPreviousContinuousMode = getContinuousMode();
        d->pageOrganizerPreviousZoomMode = d->zoomMode;
        d->pageOrganizerPreviousZoomFactor = d->zoomFactor;
    }
    d->pageOrganizerMode = true;
    d->pageOrganizerDragSourcePage = -1;
    d->pageOrganizerDropTargetPage = -1;
    clearPageOrganizerMarquee();
    d->pageOrganizerActivePage = static_cast<int>(d->document->currentPage()) + 1;
    if (d->pageOrganizerDashboardAction) {
        d->pageOrganizerDashboardAction->setChecked(true);
    }

    setPageOrganizerToolBarVisible(true);
    if (d->pageOrganizerReturnAction) {
        d->pageOrganizerReturnAction->setEnabled(true);
    }

    Okular::Settings::setViewMode(Okular::Settings::EnumViewMode::Summary);
    if (d->aViewContinuous) {
        d->aViewContinuous->setChecked(true);
    }
    d->zoomMode = ZoomFixed;
    d->zoomFactor = 0.12;
    d->blockViewport = true;
    slotRelayoutPages();
    d->blockViewport = false;
    d->pageOrganizerSelectedPages = QSet<int> {static_cast<int>(d->document->currentPage()) + 1};
    d->pageOrganizerLastSelectedPage = static_cast<int>(d->document->currentPage()) + 1;
    updatePageOrganizerSelectionActions();
    if (PageViewItem *currentItem = d->items.value(static_cast<int>(d->document->currentPage()), nullptr)) {
        center(currentItem->croppedGeometry().center().x(), currentItem->croppedGeometry().center().y());
    } else {
        scrollTo(0, 0);
    }
    slotRequestVisiblePixmaps();
    updateZoomText();
    updateCursor();
}

void PageView::leavePageOrganizerMode()
{
    if (!d->pageOrganizerMode) {
        setPageOrganizerToolBarVisible(false);
        return;
    }

    d->pageOrganizerMode = false;
    d->pageOrganizerDragSourcePage = -1;
    d->pageOrganizerDropTargetPage = -1;
    clearPageOrganizerMarquee();
    d->pageOrganizerActivePage = -1;
    d->pageOrganizerSelectedPages.clear();
    d->pageOrganizerLastSelectedPage = -1;
    if (d->pageOrganizerDashboardAction) {
        d->pageOrganizerDashboardAction->setChecked(false);
    }
    setPageOrganizerToolBarVisible(false);
    if (d->pageOrganizerReturnAction) {
        d->pageOrganizerReturnAction->setEnabled(false);
    }

    Okular::Settings::setViewMode(d->pageOrganizerPreviousViewMode);
    if (d->aViewContinuous) {
        d->aViewContinuous->setChecked(d->pageOrganizerPreviousContinuousMode);
    }
    d->zoomMode = d->pageOrganizerPreviousZoomMode;
    d->zoomFactor = d->pageOrganizerPreviousZoomFactor;
    slotRelayoutPages();
    slotRequestVisiblePixmaps();
    updateZoomText();
}

QRect PageView::pageOrganizerCardRect(const PageViewItem *item) const
{
    if (!item) {
        return {};
    }
    return item->croppedGeometry().adjusted(-18, -18, 18, 34);
}

void PageView::updatePageOrganizerMarqueeSelection(const QPoint &pos)
{
    if (!d->pageOrganizerMarqueeSelecting) {
        return;
    }

    scrollPosIntoView(pos);

    const QRect oldSelectionRect = d->mouseSelectionRect.normalized();
    d->mouseSelectionRect = QRect(d->pageOrganizerMarqueeStart, pos).normalized();

    QSet<int> selectedPages = d->pageOrganizerMarqueeAddToSelection ? d->pageOrganizerMarqueeBaseSelection : QSet<int> {};
    const QRect selectionRect = d->mouseSelectionRect.normalized();
    if (selectionRect.width() >= QApplication::startDragDistance() || selectionRect.height() >= QApplication::startDragDistance()) {
        for (const PageViewItem *item : std::as_const(d->items)) {
            if (!item || !item->isVisible()) {
                continue;
            }
            if (selectionRect.intersects(pageOrganizerCardRect(item))) {
                selectedPages.insert(item->pageNumber() + 1);
            }
        }
    }

    d->pageOrganizerSelectedPages = selectedPages;
    const QList<int> pages = selectedPageOrganizerPages();
    if (!pages.isEmpty()) {
        d->pageOrganizerActivePage = pages.last();
        d->pageOrganizerLastSelectedPage = pages.last();
        d->document->setViewportPage(d->pageOrganizerActivePage - 1, this);
    } else {
        d->pageOrganizerActivePage = -1;
        if (!d->pageOrganizerMarqueeAddToSelection) {
            d->pageOrganizerLastSelectedPage = -1;
        }
    }

    d->pageOrganizerDropTargetPage = -1;
    updatePageOrganizerSelectionActions();
    QRect updateRect = oldSelectionRect.united(d->mouseSelectionRect.normalized()).adjusted(-24, -24, 24, 40);
    updateRect.translate(-contentAreaPosition());
    viewport()->update(updateRect);
    viewport()->update();
}

void PageView::clearPageOrganizerMarquee()
{
    if (!d->pageOrganizerMarqueeSelecting && d->mouseSelectionRect.isNull()) {
        return;
    }

    const QRect updateRect = d->mouseSelectionRect.normalized().adjusted(-2, -2, 2, 2).translated(-contentAreaPosition());
    d->pageOrganizerMarqueeSelecting = false;
    d->pageOrganizerMarqueeAddToSelection = false;
    d->pageOrganizerMarqueeStart = QPoint();
    d->pageOrganizerMarqueeBaseSelection.clear();
    d->mouseSelecting = false;
    d->mouseSelectionRect.setCoords(0, 0, 0, 0);
    d->dragScrollTimer.stop();
    viewport()->update(updateRect);
}

void PageView::openPageOrganizerPageInView(int pageNumber)
{
    if (!d->document || pageNumber < 1 || pageNumber > static_cast<int>(d->document->pages())) {
        return;
    }

    const int pageIndex = pageNumber - 1;
    d->document->setViewportPage(pageIndex, nullptr);
    leavePageOrganizerMode();

    QTimer::singleShot(0, this, [this, pageIndex] {
        if (!d->document || !d->document->isOpened() || pageIndex < 0 || pageIndex >= d->items.size()) {
            return;
        }
        d->document->setViewportPage(pageIndex, nullptr);
        if (const PageViewItem *item = d->items.value(pageIndex, nullptr)) {
            scrollTo(qMax(0, item->croppedGeometry().center().x() - viewport()->width() / 2), qMax(0, item->croppedGeometry().top() - 24));
        }
        updateCursor();
    });
}

void PageView::selectPageOrganizerPage(int pageNumber, Qt::KeyboardModifiers modifiers)
{
    if (!d->document || pageNumber < 1 || pageNumber > static_cast<int>(d->document->pages())) {
        return;
    }

    const bool rangeSelection = modifiers.testFlag(Qt::ShiftModifier) && d->pageOrganizerLastSelectedPage > 0;
    const bool toggleSelection = modifiers.testFlag(Qt::ControlModifier) || modifiers.testFlag(Qt::MetaModifier);

    if (rangeSelection) {
        d->pageOrganizerSelectedPages.clear();
        const int startPage = qMin(d->pageOrganizerLastSelectedPage, pageNumber);
        const int endPage = qMax(d->pageOrganizerLastSelectedPage, pageNumber);
        for (int page = startPage; page <= endPage; ++page) {
            d->pageOrganizerSelectedPages.insert(page);
        }
    } else if (toggleSelection) {
        if (d->pageOrganizerSelectedPages.contains(pageNumber)) {
            d->pageOrganizerSelectedPages.remove(pageNumber);
        } else {
            d->pageOrganizerSelectedPages.insert(pageNumber);
            d->pageOrganizerLastSelectedPage = pageNumber;
        }
    } else if (!d->pageOrganizerSelectedPages.contains(pageNumber)) {
        d->pageOrganizerSelectedPages = QSet<int> {pageNumber};
        d->pageOrganizerLastSelectedPage = pageNumber;
    } else {
        d->pageOrganizerLastSelectedPage = pageNumber;
    }

    const QList<int> selectedPages = selectedPageOrganizerPages();
    if (d->pageOrganizerSelectedPages.contains(pageNumber)) {
        d->pageOrganizerActivePage = pageNumber;
        d->document->setViewportPage(pageNumber - 1, this);
    } else if (!selectedPages.isEmpty()) {
        d->pageOrganizerActivePage = selectedPages.last();
        d->document->setViewportPage(d->pageOrganizerActivePage - 1, this);
    } else {
        d->pageOrganizerActivePage = -1;
    }

    d->pageOrganizerDropTargetPage = -1;
    updatePageOrganizerSelectionActions();
    viewport()->update();
}

QAction *PageView::pageOrganizerAction(const QString &actionName) const
{
    return d->actionCollection ? d->actionCollection->action(actionName) : nullptr;
}

void PageView::addPageOrganizerProxyMenuAction(QMenu *menu, QAction *targetAction, const QString &text, const QIcon &fallbackIcon)
{
    QIcon icon = targetAction ? targetAction->icon() : QIcon();
    if (icon.isNull()) {
        icon = fallbackIcon;
    }

    QAction *action = menu->addAction(icon, text);
    action->setEnabled(targetAction && targetAction->isEnabled());
    if (targetAction) {
        action->setToolTip(targetAction->toolTip());
        connect(action, &QAction::triggered, this, [targetAction] {
            targetAction->trigger();
        });
    }
}

void PageView::addPageOrganizerPlaceholderMenuAction(QMenu *menu, const QString &text, const QString &featureName, const QString &iconName, const QKeySequence &shortcut)
{
    QAction *action = iconName.isEmpty() ? menu->addAction(text) : menu->addAction(QIcon::fromTheme(iconName), text);
    if (!shortcut.isEmpty()) {
        action->setShortcut(shortcut);
        action->setShortcutVisibleInContextMenu(true);
    }
    connect(action, &QAction::triggered, this, [this, featureName] {
        showPageOrganizerPlaceholder(featureName);
    });
}

void PageView::addPageOrganizerDisabledMenuAction(QMenu *menu, const QString &text, const QString &iconName, const QKeySequence &shortcut)
{
    QAction *action = iconName.isEmpty() ? menu->addAction(text) : menu->addAction(QIcon::fromTheme(iconName), text);
    action->setEnabled(false);
    if (!shortcut.isEmpty()) {
        action->setShortcut(shortcut);
        action->setShortcutVisibleInContextMenu(true);
    }
}

void PageView::showPageOrganizerContextMenu(PageViewItem *pageItem, const QPoint &globalPos)
{
    if (!pageItem || !d->document) {
        return;
    }

    const int pageNumber = pageItem->pageNumber() + 1;
    if (!d->pageOrganizerSelectedPages.contains(pageNumber)) {
        d->pageOrganizerSelectedPages = QSet<int> {pageNumber};
        d->pageOrganizerLastSelectedPage = pageNumber;
    } else if (d->pageOrganizerLastSelectedPage < 1) {
        d->pageOrganizerLastSelectedPage = pageNumber;
    }
    d->pageOrganizerActivePage = pageNumber;
    d->pageOrganizerDragSourcePage = -1;
    d->pageOrganizerDropTargetPage = -1;
    d->document->setViewportPage(pageNumber - 1, this);
    updatePageOrganizerSelectionActions();
    viewport()->update();

    const QList<int> pages = selectedPageOrganizerPages();
    const QString pageRange = pageOrganizerPageRangeArgument(pages);

    QMenu menu(this);
    menu.setObjectName(QStringLiteral("PageOrganizerContextMenu"));
    menu.addAction(new OKMenuTitle(&menu, pages.size() == 1 ? i18n("Página %1", pageNumber) : i18n("Páginas selecionadas: %1", pageRange)));

    QMenu *insertMenu = menu.addMenu(d->pageOrganizerInsertMenu ? d->pageOrganizerInsertMenu->icon() : QIcon::fromTheme(QStringLiteral("document-new")), i18n("Inserir páginas"));
    insertMenu->setEnabled(d->pageOrganizerInsertMenu && d->pageOrganizerInsertMenu->isEnabled());
    if (d->pageOrganizerInsertMenu && d->pageOrganizerInsertMenu->menu()) {
        for (QAction *insertAction : d->pageOrganizerInsertMenu->menu()->actions()) {
            insertMenu->addAction(insertAction);
        }
    }
    addPageOrganizerProxyMenuAction(&menu, d->pageOrganizerExtractAction, i18n("Extrair páginas"), QIcon::fromTheme(QStringLiteral("document-export")));
    addPageOrganizerProxyMenuAction(&menu, pageOrganizerAction(QStringLiteral("pdf_organize_replace_pages")), i18n("Substituir páginas"), QIcon::fromTheme(QStringLiteral("document-revert")));
    addPageOrganizerProxyMenuAction(&menu, d->pageOrganizerDeleteAction, i18n("Excluir páginas"), QIcon::fromTheme(QStringLiteral("edit-delete")));

    menu.addSeparator();
    addPageOrganizerProxyMenuAction(&menu, pageOrganizerAction(QStringLiteral("pdf_organize_crop_pages")), i18n("Cortar páginas..."), QIcon::fromTheme(QStringLiteral("transform-crop")));
    addPageOrganizerProxyMenuAction(&menu, d->pageOrganizerRotateRightAction, i18n("Girar páginas em sentido horário"), QIcon::fromTheme(QStringLiteral("object-rotate-right")));
    addPageOrganizerProxyMenuAction(&menu, d->pageOrganizerRotateLeftAction, i18n("Girar páginas no sentido anti-horário"), QIcon::fromTheme(QStringLiteral("object-rotate-left")));
    addPageOrganizerPlaceholderMenuAction(&menu, i18n("Transições de páginas"), i18n("Transições de páginas"), QStringLiteral("view-presentation"));

    menu.addSeparator();
    addPageOrganizerDisabledMenuAction(&menu, i18n("Recortar"), QStringLiteral("edit-cut"), QKeySequence::Cut);
    addPageOrganizerDisabledMenuAction(&menu, i18n("Copiar"), QStringLiteral("edit-copy"), QKeySequence::Copy);
    addPageOrganizerDisabledMenuAction(&menu, i18n("Colar"), QStringLiteral("edit-paste"), QKeySequence::Paste);

    menu.addSeparator();
    addPageOrganizerPlaceholderMenuAction(&menu, i18n("Rótulos de página"), i18n("Rótulos de página"), QStringLiteral("tag"));
    addPageOrganizerPlaceholderMenuAction(&menu, i18n("Imprimir páginas..."), i18n("Imprimir páginas selecionadas"), QStringLiteral("document-print"));

    menu.addSeparator();
    addPageOrganizerPlaceholderMenuAction(&menu, i18n("Miniaturas de todas as páginas incorporadas"), i18n("Miniaturas de todas as páginas incorporadas"), QStringLiteral("view-preview"));
    addPageOrganizerPlaceholderMenuAction(&menu, i18n("Remover miniaturas incorporadas"), i18n("Remover miniaturas incorporadas"), QStringLiteral("edit-clear"));

    menu.addSeparator();
    addPageOrganizerPlaceholderMenuAction(&menu, i18n("Reduzir miniaturas da página"), i18n("Reduzir miniaturas da página"), QStringLiteral("zoom-out"));
    addPageOrganizerPlaceholderMenuAction(&menu, i18n("Ampliar miniaturas da página"), i18n("Ampliar miniaturas da página"), QStringLiteral("zoom-in"));

    menu.addSeparator();
    addPageOrganizerPlaceholderMenuAction(&menu, i18n("Propriedades da página"), i18n("Propriedades da página"), QStringLiteral("document-properties"));

    menu.exec(globalPos);
}

QList<int> PageView::selectedPageOrganizerPages() const
{
    QList<int> pages;
    pages.reserve(d->pageOrganizerSelectedPages.size());
    for (const int page : std::as_const(d->pageOrganizerSelectedPages)) {
        pages.append(page);
    }
    std::sort(pages.begin(), pages.end());
    return pages;
}

int PageView::pageOrganizerInsertionAnchorPage() const
{
    if (!d->document || !d->document->isOpened() || d->document->pages() < 1) {
        return 0;
    }

    const int pageCount = static_cast<int>(d->document->pages());
    if (d->pageOrganizerMode) {
        if (d->pageOrganizerActivePage >= 1 && d->pageOrganizerActivePage <= pageCount) {
            return d->pageOrganizerActivePage;
        }

        const QList<int> pages = selectedPageOrganizerPages();
        if (!pages.isEmpty()) {
            return pages.last();
        }
    }

    return qBound(1, static_cast<int>(d->document->currentPage()) + 1, pageCount);
}

QString PageView::pageOrganizerPageRangeArgument(const QList<int> &pages) const
{
    QStringList ranges;
    int index = 0;
    while (index < pages.size()) {
        const int startPage = pages[index];
        int endPage = startPage;
        while (index + 1 < pages.size() && pages[index + 1] == endPage + 1) {
            ++index;
            endPage = pages[index];
        }
        if (startPage == endPage) {
            ranges.append(QString::number(startPage));
        } else {
            ranges.append(QStringLiteral("%1-%2").arg(startPage).arg(endPage));
        }
        ++index;
    }
    return ranges.join(QLatin1Char(','));
}

QString PageView::pageOrganizerSelectionLabel(const QList<int> &pages) const
{
    return i18np("1 página", "%1 páginas", pages.size());
}

void PageView::updatePageOrganizerSelectionActions()
{
    const bool hasSelection = !d->pageOrganizerSelectedPages.isEmpty();
    const bool canMutateLocalPdf = d->document && d->document->isOpened() && d->document->pages() > 0 && isLocalPdfUrl(d->document->currentDocument());
    const bool enableSelectionActions = d->pageOrganizerMode && canMutateLocalPdf && hasSelection;

    for (QAction *action : std::as_const(d->pageOrganizerSelectionActions)) {
        action->setEnabled(enableSelectionActions);
    }
    if (d->pageOrganizerDeleteAction && d->document) {
        d->pageOrganizerDeleteAction->setEnabled(enableSelectionActions && d->pageOrganizerSelectedPages.size() < static_cast<int>(d->document->pages()));
    }
    if (QAction *swapAction = pageOrganizerAction(QStringLiteral("pdf_organize_swap_pages"))) {
        swapAction->setEnabled(enableSelectionActions && d->pageOrganizerSelectedPages.size() == 2);
    }

    const QList<int> pages = selectedPageOrganizerPages();
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    if (d->pageOrganizerDeleteAction) {
        d->pageOrganizerDeleteAction->setToolTip(hasSelection ? i18n("Excluir seleção: %1", selectionLabel) : i18n("Selecione páginas para excluir"));
    }
    if (d->pageOrganizerExtractAction) {
        d->pageOrganizerExtractAction->setToolTip(hasSelection ? i18n("Extrair seleção para um novo PDF: %1", selectionLabel) : i18n("Selecione páginas para extrair"));
    }
    if (d->pageOrganizerRotateLeftAction) {
        d->pageOrganizerRotateLeftAction->setToolTip(hasSelection ? i18n("Girar seleção 90° à esquerda: %1", selectionLabel) : i18n("Selecione páginas para girar"));
    }
    if (d->pageOrganizerRotateRightAction) {
        d->pageOrganizerRotateRightAction->setToolTip(hasSelection ? i18n("Girar seleção 90° à direita: %1", selectionLabel) : i18n("Selecione páginas para girar"));
    }
    if (QAction *reverseAction = pageOrganizerAction(QStringLiteral("pdf_organize_reverse_pages"))) {
        reverseAction->setToolTip(hasSelection ? i18n("Reverter a ordem da seleção: %1", selectionLabel) : i18n("Selecione páginas para reverter"));
    }
    if (QAction *moveAction = pageOrganizerAction(QStringLiteral("pdf_organize_move_pages"))) {
        moveAction->setToolTip(hasSelection ? i18n("Mover seleção: %1", selectionLabel) : i18n("Selecione páginas para mover"));
    }
    if (QAction *duplicateAction = pageOrganizerAction(QStringLiteral("pdf_organize_duplicate_pages"))) {
        duplicateAction->setToolTip(hasSelection ? i18n("Duplicar seleção: %1", selectionLabel) : i18n("Selecione páginas para duplicar"));
    }
    if (QAction *replaceAction = pageOrganizerAction(QStringLiteral("pdf_organize_replace_pages"))) {
        replaceAction->setToolTip(hasSelection ? i18n("Substituir seleção por outro PDF: %1", selectionLabel) : i18n("Selecione páginas para substituir"));
    }
    if (QAction *splitAction = pageOrganizerAction(QStringLiteral("pdf_organize_split_pages"))) {
        splitAction->setToolTip(hasSelection ? i18n("Dividir seleção em arquivos: %1", selectionLabel) : i18n("Selecione páginas para dividir"));
    }
    if (QAction *swapAction = pageOrganizerAction(QStringLiteral("pdf_organize_swap_pages"))) {
        swapAction->setToolTip(d->pageOrganizerSelectedPages.size() == 2 ? i18n("Trocar as duas páginas selecionadas") : i18n("Selecione exatamente duas páginas para trocar"));
    }
    if (QAction *interleaveAction = pageOrganizerAction(QStringLiteral("pdf_organize_interleave_pages"))) {
        interleaveAction->setToolTip(hasSelection ? i18n("Intercalar seleção com páginas de outro PDF: %1", selectionLabel) : i18n("Selecione páginas para intercalar"));
    }
    if (QAction *cropAction = pageOrganizerAction(QStringLiteral("pdf_organize_crop_pages"))) {
        cropAction->setToolTip(hasSelection ? i18n("Cortar seleção: %1", selectionLabel) : i18n("Selecione páginas para cortar"));
    }
    if (QAction *resizeAction = pageOrganizerAction(QStringLiteral("pdf_organize_resize_pages"))) {
        resizeAction->setToolTip(hasSelection ? i18n("Redimensionar seleção: %1", selectionLabel) : i18n("Selecione páginas para redimensionar"));
    }
}

void PageView::clearPageOrganizerSelection()
{
    d->pageOrganizerSelectedPages.clear();
    d->pageOrganizerLastSelectedPage = -1;
    d->pageOrganizerActivePage = -1;
    d->pageOrganizerDragSourcePage = -1;
    d->pageOrganizerDropTargetPage = -1;
    updatePageOrganizerSelectionActions();
    viewport()->update();
}

QString PageView::nativePdfHelper() const
{
    QString helper = QStandardPaths::findExecutable(QStringLiteral("okular-native-bookmark"));
    if (helper.isEmpty()) {
        const QString localHelper = QStandardPaths::writableLocation(QStandardPaths::HomeLocation) + QStringLiteral("/.local/bin/okular-native-bookmark");
        if (QFileInfo(localHelper).isExecutable()) {
            helper = localHelper;
        }
    }
    return helper;
}

bool PageView::ensureWritableLocalPdf(QString *pdfPath, const QString &featureName)
{
    if (!d->document || !d->document->isOpened()) {
        displayMessage(i18n("Abra um PDF local antes de usar %1.", featureName), QString(), PageViewMessage::Warning);
        return false;
    }

    const QUrl documentUrl = d->document->currentDocument();
    QString path;
    if (!isLocalPdfUrl(documentUrl, &path)) {
        displayMessage(i18n("%1 só funciona com PDFs locais nesta versão inicial.", featureName), QString(), PageViewMessage::Warning);
        return false;
    }

    QFileInfo pdfInfo(path);
    if (!pdfInfo.isFile() || !pdfInfo.isWritable()) {
        displayMessage(i18n("O arquivo PDF atual não pode ser escrito: %1", path), QString(), PageViewMessage::Warning);
        return false;
    }

    *pdfPath = path;
    return true;
}

bool PageView::runNativePdfHelper(const QStringList &arguments, const QString &busyMessage, const QString &successMessage)
{
    const QString helper = nativePdfHelper();
    if (helper.isEmpty()) {
        displayMessage(i18n("Helper okular-native-bookmark não encontrado."), QString(), PageViewMessage::Error);
        return false;
    }

    if (!busyMessage.isEmpty()) {
        displayMessage(busyMessage);
    }

    QProcess process;
    process.setProgram(helper);
    process.setArguments(arguments);
    process.start();
    if (!process.waitForFinished(120000)) {
        process.kill();
        process.waitForFinished();
        displayMessage(i18n("A operação de páginas demorou demais e foi interrompida."), QString(), PageViewMessage::Error);
        return false;
    }

    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        displayMessage(i18n("Não foi possível modificar as páginas do PDF."), stderrText, PageViewMessage::Error);
        return false;
    }

    if (!successMessage.isEmpty()) {
        displayMessage(successMessage);
    }
    return true;
}

QString PageView::ensurePageOrganizerBackup(const QString &pdfPath)
{
    if (pdfPath.isEmpty()) {
        return QString();
    }

    const auto existing = d->pageOrganizerOriginalBackups.constFind(pdfPath);
    if (existing != d->pageOrganizerOriginalBackups.constEnd() && QFileInfo::exists(existing.value())) {
        return existing.value();
    }

    const QFileInfo pdfInfo(pdfPath);
    const QString backupDirPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/page-organizer-backups");
    QDir backupDir;
    if (!backupDir.mkpath(backupDirPath)) {
        displayMessage(i18n("Não foi possível criar o diretório de backup temporário para organizar páginas."), backupDirPath, PageViewMessage::Error);
        return QString();
    }

    const QString backupPath = backupDirPath + QLatin1Char('/') + QStringLiteral("%1-%2-%3.original.pdf")
                                                     .arg(QString::number(QCoreApplication::applicationPid()), QString::number(QDateTime::currentMSecsSinceEpoch()), pdfInfo.fileName());
    if (!QFile::copy(pdfPath, backupPath)) {
        displayMessage(i18n("Não foi possível preservar uma cópia temporária do PDF antes de organizar páginas."), backupPath, PageViewMessage::Error);
        return QString();
    }

    d->pageOrganizerOriginalBackups.insert(pdfPath, backupPath);
    return backupPath;
}

void PageView::reloadDocumentAfterNativePdfMutation()
{
    if (d->actionCollection) {
        if (QAction *reloadAction = d->actionCollection->action(QStringLiteral("file_reload"))) {
            QTimer::singleShot(0, reloadAction, &QAction::trigger);
            return;
        }
    }
    QTimer::singleShot(0, d->document, &Okular::Document::reloadDocument);
}

void PageView::insertPagesFromFileAfterCurrentPage()
{
    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Inserir de arquivo"))) {
        return;
    }

    QMimeDatabase mimeDatabase;
    const QString filter = i18n("Arquivos PDF (%1)", mimeDatabase.mimeTypeForName(QStringLiteral("application/pdf")).globPatterns().join(QLatin1Char(' ')));
    const QUrl sourceUrl = QFileDialog::getOpenFileUrl(window(), i18n("Inserir páginas de arquivo"), QUrl(), filter);
    if (!sourceUrl.isLocalFile()) {
        return;
    }

    const int defaultAnchorPage = pageOrganizerInsertionAnchorPage();
    if (defaultAnchorPage < 1) {
        displayMessage(i18n("Selecione uma página de referência para inserir páginas."), QString(), PageViewMessage::Info);
        return;
    }

    const QString helper = nativePdfHelper();
    if (helper.isEmpty()) {
        displayMessage(i18n("Helper okular-native-bookmark não encontrado."), QString(), PageViewMessage::Error);
        return;
    }

    PageOrganizerInsertPlan insertPlan;
    if (!showPageOrganizerInsertFilesDialog(window(), helper, sourceUrl, filter, static_cast<int>(d->document->pages()), defaultAnchorPage, &insertPlan)) {
        return;
    }

    int afterPage = defaultAnchorPage;
    switch (insertPlan.position) {
    case PageOrganizerInsertPosition::BeforePage:
        afterPage = qMax(0, insertPlan.referencePage - 1);
        break;
    case PageOrganizerInsertPosition::AfterPage:
        afterPage = insertPlan.referencePage;
        break;
    case PageOrganizerInsertPosition::Beginning:
        afterPage = 0;
        break;
    case PageOrganizerInsertPosition::End:
        afterPage = static_cast<int>(d->document->pages());
        break;
    }

    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }

    bool mutated = false;
    int insertionCursor = afterPage;
    int totalInsertedPages = 0;
    for (const PageOrganizerInsertSource &source : std::as_const(insertPlan.sources)) {
        QStringList arguments;
        arguments << QStringLiteral("insert-file") << pdfPath << QStringLiteral("--source") << source.path << QStringLiteral("--after-page") << QString::number(insertionCursor);
        if (!source.pageRange.trimmed().isEmpty()) {
            arguments << QStringLiteral("--source-pages") << source.pageRange.trimmed();
        }

        if (!runNativePdfHelper(arguments, i18n("Inserindo páginas de %1...", QFileInfo(source.path).fileName()), QString())) {
            if (mutated) {
                Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
            }
            return;
        }
        mutated = true;
        insertionCursor += source.selectedPageCount;
        totalInsertedPages += source.selectedPageCount;
    }

    if (mutated) {
        displayMessage(i18np("1 página inserida. Use Salvar para manter ou Descartar ao fechar para reverter.",
                             "%1 páginas inseridas. Use Salvar para manter ou Descartar ao fechar para reverter.",
                             totalInsertedPages));
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::insertBlankPageAfterCurrentPage()
{
    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Inserir página em branco"))) {
        return;
    }

    const int afterPage = pageOrganizerInsertionAnchorPage();
    if (afterPage < 1) {
        displayMessage(i18n("Selecione uma página de referência para inserir depois dela."), QString(), PageViewMessage::Info);
        return;
    }
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("insert-blank") << pdfPath << QStringLiteral("--after-page") << QString::number(afterPage),
                           i18n("Inserindo página em branco depois da página %1...", afterPage),
                           i18n("Página em branco inserida depois da página %1. Use Salvar para manter ou Descartar ao fechar para reverter.", afterPage))) {
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::movePageAfterPage(int sourcePage, int afterPage)
{
    if (sourcePage < 1 || afterPage < 0 || sourcePage == afterPage) {
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Reorganizar páginas por arraste"))) {
        return;
    }

    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("move-page-after") << pdfPath << QStringLiteral("--source-page") << QString::number(sourcePage) << QStringLiteral("--after-page") << QString::number(afterPage),
                           i18n("Movendo página %1 para depois da página %2...", sourcePage, afterPage),
                           i18n("Página %1 movida. Use Salvar para manter ou Descartar ao fechar para reverter.", sourcePage))) {
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::moveSelectedPagesAfterPage(int afterPage)
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty() || afterPage < 0 || d->pageOrganizerSelectedPages.contains(afterPage)) {
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Reorganizar páginas por arraste"))) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("move-pages-after") << pdfPath << QStringLiteral("--pages") << pageRange << QStringLiteral("--after-page") << QString::number(afterPage),
                           i18n("Movendo %1 para depois da página %2...", selectionLabel, afterPage),
                           i18n("Seleção movida (%1). Use Salvar para manter ou Descartar ao fechar para reverter.", selectionLabel))) {
        clearPageOrganizerSelection();
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::moveSelectedPagesWithDialog()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para mover."), QString(), PageViewMessage::Info);
        return;
    }
    if (!d->document) {
        return;
    }

    const int pageCount = static_cast<int>(d->document->pages());
    bool ok = false;
    const int afterPage = QInputDialog::getInt(window(),
                                               i18n("Mover páginas"),
                                               i18n("Mover a seleção para depois da página abaixo. Use 0 para mover para o início."),
                                               pages.last(),
                                               0,
                                               pageCount,
                                               1,
                                               &ok);
    if (!ok) {
        return;
    }
    if (d->pageOrganizerSelectedPages.contains(afterPage)) {
        displayMessage(i18n("Escolha uma página fora da seleção como destino."), QString(), PageViewMessage::Warning);
        return;
    }
    moveSelectedPagesAfterPage(afterPage);
}

void PageView::reverseSelectedPages()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.size() < 2) {
        displayMessage(i18n("Selecione duas ou mais páginas para reverter a ordem."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Reverter páginas"))) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("reverse-pages") << pdfPath << QStringLiteral("--pages") << pageRange,
                           i18n("Revertendo a ordem de %1...", selectionLabel),
                           i18n("Ordem revertida (%1). Use Salvar para manter ou Descartar ao fechar para reverter.", selectionLabel))) {
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::duplicateSelectedPages()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para duplicar."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Duplicar páginas"))) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("duplicate-pages") << pdfPath << QStringLiteral("--pages") << pageRange,
                           i18n("Duplicando %1...", selectionLabel),
                           i18n("Seleção duplicada (%1). Use Salvar para manter ou Descartar ao fechar para reverter.", selectionLabel))) {
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::replaceSelectedPagesFromFile()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para substituir."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Substituir páginas"))) {
        return;
    }

    QMimeDatabase mimeDatabase;
    const QString filter = i18n("Arquivos PDF (%1)", mimeDatabase.mimeTypeForName(QStringLiteral("application/pdf")).globPatterns().join(QLatin1Char(' ')));
    const QUrl sourceUrl = QFileDialog::getOpenFileUrl(window(), i18n("Substituir seleção por páginas de arquivo"), QUrl(), filter);
    if (!sourceUrl.isLocalFile()) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("replace-pages") << pdfPath << QStringLiteral("--pages") << pageRange << QStringLiteral("--source") << sourceUrl.toLocalFile(),
                           i18n("Substituindo %1 por páginas de %2...", selectionLabel, sourceUrl.fileName()),
                           i18n("Seleção substituída (%1). Use Salvar para manter ou Descartar ao fechar para reverter.", selectionLabel))) {
        clearPageOrganizerSelection();
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::splitSelectedPagesToFiles()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para dividir em arquivos."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Dividir PDF"))) {
        return;
    }

    const QFileInfo pdfInfo(pdfPath);
    const QString outputDir = QFileDialog::getExistingDirectory(window(),
                                                               i18n("Salvar páginas divididas em"),
                                                               pdfInfo.dir().absolutePath(),
                                                               QFileDialog::ShowDirsOnly);
    if (outputDir.isEmpty()) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString prefix = pdfInfo.completeBaseName() + QStringLiteral("-paginas");
    if (runNativePdfHelper(QStringList() << QStringLiteral("split-pages") << pdfPath << QStringLiteral("--pages") << pageRange << QStringLiteral("--output-dir") << outputDir << QStringLiteral("--prefix") << prefix,
                           i18n("Dividindo %1 em arquivos PDF separados...", selectionLabel),
                           i18n("Arquivos de %1 gravados em %2.", selectionLabel, QDir::toNativeSeparators(outputDir)))) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(outputDir));
    }
}

void PageView::swapSelectedPages()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.size() != 2) {
        displayMessage(i18n("Selecione exatamente duas páginas para trocar."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Trocar páginas"))) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("swap-pages") << pdfPath << QStringLiteral("--pages") << pageRange,
                           i18n("Trocando páginas %1 e %2...", pages.at(0), pages.at(1)),
                           i18n("Páginas %1 e %2 trocadas. Use Salvar para manter ou Descartar ao fechar para reverter.", pages.at(0), pages.at(1)))) {
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::interleaveSelectedPagesFromFile()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione páginas para intercalar com outro PDF."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Intercalar páginas"))) {
        return;
    }

    QMimeDatabase mimeDatabase;
    const QString filter = i18n("Arquivos PDF (%1)", mimeDatabase.mimeTypeForName(QStringLiteral("application/pdf")).globPatterns().join(QLatin1Char(' ')));
    const QUrl sourceUrl = QFileDialog::getOpenFileUrl(window(), i18n("Intercalar com páginas de arquivo"), QUrl(), filter);
    if (!sourceUrl.isLocalFile()) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("interleave-pages") << pdfPath << QStringLiteral("--pages") << pageRange << QStringLiteral("--source") << sourceUrl.toLocalFile(),
                           i18n("Intercalando %1 com %2...", selectionLabel, sourceUrl.fileName()),
                           i18n("Páginas intercaladas com %1. Use Salvar para manter ou Descartar ao fechar para reverter.", sourceUrl.fileName()))) {
        clearPageOrganizerSelection();
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::cropSelectedPages()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para cortar."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Cortar páginas"))) {
        return;
    }

    QDialog dialog(window());
    dialog.setWindowTitle(i18n("Cortar páginas"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *formLayout = new QFormLayout;
    layout->addLayout(formLayout);

    auto makeMarginSpinBox = [] {
        auto *spinBox = new QDoubleSpinBox;
        spinBox->setRange(0.0, 10000.0);
        spinBox->setDecimals(2);
        spinBox->setSingleStep(1.0);
        spinBox->setSuffix(i18nc("@label PDF measurement unit", " pt"));
        return spinBox;
    };
    QDoubleSpinBox *leftSpinBox = makeMarginSpinBox();
    QDoubleSpinBox *topSpinBox = makeMarginSpinBox();
    QDoubleSpinBox *rightSpinBox = makeMarginSpinBox();
    QDoubleSpinBox *bottomSpinBox = makeMarginSpinBox();
    formLayout->addRow(i18n("Margem esquerda:"), leftSpinBox);
    formLayout->addRow(i18n("Margem superior:"), topSpinBox);
    formLayout->addRow(i18n("Margem direita:"), rightSpinBox);
    formLayout->addRow(i18n("Margem inferior:"), bottomSpinBox);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttonBox);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    const QLocale cLocale = QLocale::c();
    if (runNativePdfHelper(QStringList() << QStringLiteral("crop-pages") << pdfPath << QStringLiteral("--pages") << pageRange << QStringLiteral("--left") << cLocale.toString(leftSpinBox->value(), 'f', 2)
                                           << QStringLiteral("--top") << cLocale.toString(topSpinBox->value(), 'f', 2) << QStringLiteral("--right") << cLocale.toString(rightSpinBox->value(), 'f', 2)
                                           << QStringLiteral("--bottom") << cLocale.toString(bottomSpinBox->value(), 'f', 2),
                           i18n("Aplicando corte a %1...", selectionLabel),
                           i18n("Corte aplicado (%1). Use Salvar para manter ou Descartar ao fechar para reverter.", selectionLabel))) {
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::resizeSelectedPages()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para redimensionar."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Redimensionar páginas"))) {
        return;
    }

    double defaultWidth = 595.0;
    double defaultHeight = 842.0;
    if (d->document) {
        if (const Okular::Page *page = d->document->page(pages.first() - 1)) {
            defaultWidth = page->width();
            defaultHeight = page->height();
        }
    }

    QDialog dialog(window());
    dialog.setWindowTitle(i18n("Redimensionar páginas"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *formLayout = new QFormLayout;
    layout->addLayout(formLayout);

    auto makeSizeSpinBox = [] {
        auto *spinBox = new QDoubleSpinBox;
        spinBox->setRange(1.0, 20000.0);
        spinBox->setDecimals(2);
        spinBox->setSingleStep(10.0);
        spinBox->setSuffix(i18nc("@label PDF measurement unit", " pt"));
        return spinBox;
    };
    QDoubleSpinBox *widthSpinBox = makeSizeSpinBox();
    QDoubleSpinBox *heightSpinBox = makeSizeSpinBox();
    widthSpinBox->setValue(defaultWidth);
    heightSpinBox->setValue(defaultHeight);
    formLayout->addRow(i18n("Largura:"), widthSpinBox);
    formLayout->addRow(i18n("Altura:"), heightSpinBox);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttonBox);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    const QLocale cLocale = QLocale::c();
    if (runNativePdfHelper(QStringList() << QStringLiteral("resize-pages") << pdfPath << QStringLiteral("--pages") << pageRange << QStringLiteral("--width") << cLocale.toString(widthSpinBox->value(), 'f', 2)
                                           << QStringLiteral("--height") << cLocale.toString(heightSpinBox->value(), 'f', 2),
                           i18n("Redimensionando %1...", selectionLabel),
                           i18n("Redimensionamento aplicado (%1). Use Salvar para manter ou Descartar ao fechar para reverter.", selectionLabel))) {
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::deleteSelectedPages()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para excluir."), QString(), PageViewMessage::Info);
        return;
    }
    if (d->document && pages.size() >= static_cast<int>(d->document->pages())) {
        displayMessage(i18n("Não é possível excluir todas as páginas do PDF."), QString(), PageViewMessage::Warning);
        return;
    }

    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const auto answer = KMessageBox::questionTwoActions(this,
                                                        i18n("Excluir permanentemente a seleção (%1) deste PDF?", selectionLabel),
                                                        i18n("Excluir páginas"),
                                                        KGuiItem(i18n("Excluir"), QStringLiteral("edit-delete")),
                                                        KStandardGuiItem::cancel());
    if (answer != KMessageBox::PrimaryAction) {
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Excluir páginas"))) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    if (runNativePdfHelper(QStringList() << QStringLiteral("delete-pages") << pdfPath << QStringLiteral("--pages") << pageRange,
                           i18n("Excluindo %1...", selectionLabel),
                           i18n("Seleção excluída (%1). Use Salvar para manter ou Descartar ao fechar para reverter.", selectionLabel))) {
        clearPageOrganizerSelection();
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::extractSelectedPages()
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para extrair."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Extrair páginas"))) {
        return;
    }

    const QFileInfo pdfInfo(pdfPath);
    QMimeDatabase mimeDatabase;
    const QString filter = i18n("Arquivos PDF (%1)", mimeDatabase.mimeTypeForName(QStringLiteral("application/pdf")).globPatterns().join(QLatin1Char(' ')));
    QString rangeForName = pageOrganizerPageRangeArgument(pages);
    rangeForName.replace(QLatin1Char(','), QLatin1Char('_'));
    const QUrl defaultUrl = QUrl::fromLocalFile(pdfInfo.dir().absoluteFilePath(QStringLiteral("%1-paginas-%2.pdf").arg(pdfInfo.completeBaseName(), rangeForName)));
    const QUrl outputUrl = QFileDialog::getSaveFileUrl(window(), i18n("Extrair páginas selecionadas"), defaultUrl, filter);
    if (!outputUrl.isLocalFile()) {
        return;
    }

    const QString outputPath = outputUrl.toLocalFile();
    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    if (runNativePdfHelper(QStringList() << QStringLiteral("extract-pages") << pdfPath << QStringLiteral("--pages") << pageRange << QStringLiteral("--output") << outputPath,
                           i18n("Extraindo %1 para um novo PDF...", selectionLabel),
                           i18n("Seleção extraída (%1) para %2.", selectionLabel, QFileInfo(outputPath).fileName()))) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(outputPath));
    }
}

void PageView::rotateSelectedPagesClockwise()
{
    rotateSelectedPages(90);
}

void PageView::rotateSelectedPagesCounterClockwise()
{
    rotateSelectedPages(270);
}

void PageView::rotateSelectedPages(int angle)
{
    const QList<int> pages = selectedPageOrganizerPages();
    if (pages.isEmpty()) {
        displayMessage(i18n("Selecione uma ou mais páginas para girar."), QString(), PageViewMessage::Info);
        return;
    }

    QString pdfPath;
    if (!ensureWritableLocalPdf(&pdfPath, i18n("Girar páginas"))) {
        return;
    }

    const QString pageRange = pageOrganizerPageRangeArgument(pages);
    const QString selectionLabel = pageOrganizerSelectionLabel(pages);
    const QString backupPath = ensurePageOrganizerBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return;
    }
    const QString directionText = angle == 90 ? i18n("à direita") : i18n("à esquerda");
    if (runNativePdfHelper(QStringList() << QStringLiteral("rotate-pages") << pdfPath << QStringLiteral("--pages") << pageRange << QStringLiteral("--angle") << QString::number(angle),
                           i18n("Girando %1 %2...", selectionLabel, directionText),
                           i18n("Seleção girada %1 (%2). Use Salvar para manter ou Descartar ao fechar para reverter.", directionText, selectionLabel))) {
        Q_EMIT pageOrganizerPdfMutated(pdfPath, backupPath);
    }
}

void PageView::showPageOrganizerPlaceholder(const QString &featureName)
{
    displayMessage(i18n("%1 ainda é um ícone preparatório nesta versão. O dashboard funcional já cobre seleção múltipla, arraste, excluir, extrair e girar páginas.", featureName), QString(), PageViewMessage::Info);
}

void PageView::addNativeBookmarkForCurrentPage()
{
    if (!d->document || !d->document->isOpened()) {
        displayMessage(i18n("Abra um PDF local antes de adicionar um bookmark nativo."), QString(), PageViewMessage::Warning);
        return;
    }

    const QUrl documentUrl = d->document->currentDocument();
    if (!documentUrl.isLocalFile()) {
        displayMessage(i18n("Bookmarks nativos só podem ser gravados em PDFs locais nesta versão."), QString(), PageViewMessage::Warning);
        return;
    }

    const QString pdfPath = documentUrl.toLocalFile();
    QFileInfo pdfInfo(pdfPath);
    if (!pdfInfo.isFile() || !pdfInfo.isWritable()) {
        displayMessage(i18n("O arquivo PDF atual não pode ser escrito: %1", pdfPath), QString(), PageViewMessage::Warning);
        return;
    }

    const int pageNumber = static_cast<int>(d->document->currentPage()) + 1;
    const QString defaultTitle = i18n("Página %1", pageNumber);

    QWidget *anchor = window();
    QDialog titleDialog(anchor, Qt::Widget);
    titleDialog.setObjectName(QStringLiteral("OkularNativeBookmarkTitleDialog"));
    titleDialog.setWindowTitle(i18n("Adicionar bookmark nativo"));
    titleDialog.setModal(true);
    titleDialog.setSizeGripEnabled(false);

    auto *layout = new QVBoxLayout(&titleDialog);
    layout->setContentsMargins(14, 18, 14, 14);
    layout->setSpacing(0);
    layout->addSpacing(26);

    auto *label = new QLabel(i18n("Nome do bookmark para a página %1:", pageNumber), &titleDialog);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    layout->addWidget(label);
    layout->addSpacing(32);

    auto *titleEdit = new QLineEdit(defaultTitle, &titleDialog);
    titleEdit->selectAll();
    titleEdit->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    layout->addWidget(titleEdit);
    layout->addStretch(1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &titleDialog);
    if (QPushButton *okButton = buttons->button(QDialogButtonBox::Ok)) {
        okButton->setDefault(true);
        okButton->setAutoDefault(true);
    }
    if (QPushButton *cancelButton = buttons->button(QDialogButtonBox::Cancel)) {
        cancelButton->setAutoDefault(false);
    }
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &titleDialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &titleDialog, &QDialog::reject);
    connect(titleEdit, &QLineEdit::returnPressed, &titleDialog, &QDialog::accept);

    const QSize targetSize(anchor ? std::clamp(anchor->width() / 4, 340, 400) : 360, anchor ? std::clamp(anchor->height() / 4, 220, 260) : 240);
    titleDialog.setFixedSize(targetSize);
    const auto centerDialog = [&titleDialog, anchor]() {
        if (!anchor) {
            return;
        }
        titleDialog.move(anchor->rect().center() - QPoint(titleDialog.width() / 2, titleDialog.height() / 2));
    };
    centerDialog();
    titleEdit->setFocus(Qt::OtherFocusReason);

    if (titleDialog.exec() != QDialog::Accepted) {
        return;
    }

    QString title = titleEdit->text().trimmed();
    if (title.isEmpty()) {
        return;
    }

    QString helper = QStandardPaths::findExecutable(QStringLiteral("okular-native-bookmark"));
    if (helper.isEmpty()) {
        const QString localHelper = QStandardPaths::writableLocation(QStandardPaths::HomeLocation) + QStringLiteral("/.local/bin/okular-native-bookmark");
        if (QFileInfo(localHelper).isExecutable()) {
            helper = localHelper;
        }
    }
    if (helper.isEmpty()) {
        displayMessage(i18n("Helper okular-native-bookmark não encontrado."), QString(), PageViewMessage::Error);
        return;
    }

    QProcess process;
    process.setProgram(helper);
    process.setArguments(QStringList() << QStringLiteral("add") << pdfPath << QStringLiteral("--title") << title << QStringLiteral("--page") << QString::number(pageNumber));
    process.start();
    if (!process.waitForFinished(120000)) {
        process.kill();
        process.waitForFinished();
        displayMessage(i18n("A gravação do bookmark nativo demorou demais e foi interrompida."), QString(), PageViewMessage::Error);
        return;
    }

    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        displayMessage(i18n("Não foi possível gravar o bookmark nativo."), stderrText, PageViewMessage::Error);
        return;
    }

    displayMessage(i18n("Bookmark nativo '%1' gravado na página %2. Reabrindo o PDF...", title, pageNumber));
    if (d->actionCollection) {
        if (QAction *reloadAction = d->actionCollection->action(QStringLiteral("file_reload"))) {
            QTimer::singleShot(0, reloadAction, &QAction::trigger);
            return;
        }
    }
    QTimer::singleShot(0, d->document, &Okular::Document::reloadDocument);
}

void PageView::openAiChatDialog(const QString &providerId, const QString &providerName, const QString &iconPath)
{
    if (!d->document || !d->document->isOpened()) {
        displayMessage(i18n("Abra um PDF antes de conversar com %1.", providerName), QString(), PageViewMessage::Warning);
        return;
    }

    QString documentTitle = d->document->metaData(QStringLiteral("DocumentTitle")).toString().trimmed();
    if (documentTitle.isEmpty()) {
        documentTitle = d->document->currentDocument().fileName();
    }
    if (documentTitle.isEmpty()) {
        documentTitle = i18n("Documento atual");
    }

    const QString documentUrl = d->document->currentDocument().toString(QUrl::FullyEncoded);
    const QIcon providerIcon = iconPath.startsWith(QLatin1Char(':')) ? QIcon(iconPath) : QIcon::fromTheme(iconPath);
    auto *dialog = new AiChatDialog(providerId, providerName, providerIcon, documentTitle, documentUrl, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    const AiDocumentContext context = buildAiDocumentContext(d->document, static_cast<int>(d->document->currentPage()));
    dialog->setDocumentContext(context.statusText, context.contextText, context.cachePath);
    dialog->resizeToHalfOf(window());
    dialog->show();
    QTimer::singleShot(0, dialog, [this, dialog] {
        dialog->resizeToHalfOf(window());
    });
    QTimer::singleShot(250, dialog, [this, dialog] {
        dialog->resizeToHalfOf(window());
    });
    dialog->raise();
    dialog->activateWindow();
}

void PageView::launchAiTranslation(const QString &provider, const QString &providerName, const QString &text)
{
    const QString prompt = QStringLiteral("Traduza para o português: %1").arg(text);

    QClipboard *cb = QApplication::clipboard();
    cb->setText(prompt, QClipboard::Clipboard);

    QString helper = QStandardPaths::findExecutable(QStringLiteral("okular-ai-translate"));
    if (helper.isEmpty()) {
        const QString localHelper = QStandardPaths::writableLocation(QStandardPaths::HomeLocation) + QStringLiteral("/.local/bin/okular-ai-translate");
        if (QFileInfo(localHelper).isExecutable()) {
            helper = localHelper;
        }
    }
    if (helper.isEmpty()) {
        d->messageWindow->display(i18n("Prompt de tradução para %1 copiado para a área de transferência.", providerName));
        return;
    }

    if (QProcess::startDetached(helper, QStringList() << provider)) {
        d->messageWindow->display(i18n("Prompt de tradução enviado para %1.", providerName));
    } else {
        d->messageWindow->display(i18n("Não foi possível abrir o helper de tradução; o prompt foi copiado."), QString(), PageViewMessage::Warning);
    }
}

QMenu *PageView::createProcessLinkMenu(PageViewItem *item, const QPoint eventPos)
{
    // check if the right-click was over a link
    const double nX = item->absToPageX(eventPos.x());
    const double nY = item->absToPageY(eventPos.y());
    const Okular::ObjectRect *rect = item->page()->objectRect(Okular::ObjectRect::Action, nX, nY, item->uncroppedWidth(), item->uncroppedHeight());
    if (rect) {
        const Okular::Action *link = static_cast<const Okular::Action *>(rect->object());

        if (!link) {
            return nullptr;
        }

        QMenu *menu = new QMenu(this);

        // creating the menu and its actions
        QAction *processLink = menu->addAction(i18n("Follow This Link"));
        processLink->setObjectName(QStringLiteral("ProcessLinkAction"));
        if (link->actionType() == Okular::Action::Sound) {
            processLink->setText(i18n("Play this Sound"));
            if (Okular::AudioPlayer::instance()->state() == Okular::AudioPlayer::PlayingState) {
                QAction *actStopSound = menu->addAction(i18n("Stop Sound"));
                connect(actStopSound, &QAction::triggered, []() { Okular::AudioPlayer::instance()->stopPlaybacks(); });
            }
        }

        if (dynamic_cast<const Okular::BrowseAction *>(link)) {
            QAction *actCopyLinkLocation = menu->addAction(QIcon::fromTheme(QStringLiteral("edit-copy")), i18n("Copy Link Address"));
            actCopyLinkLocation->setObjectName(QStringLiteral("CopyLinkLocationAction"));
            connect(actCopyLinkLocation, &QAction::triggered, menu, [link]() {
                const Okular::BrowseAction *browseLink = static_cast<const Okular::BrowseAction *>(link);
                QClipboard *cb = QApplication::clipboard();
                cb->setText(browseLink->url().toDisplayString(), QClipboard::Clipboard);
                if (cb->supportsSelection()) {
                    cb->setText(browseLink->url().toDisplayString(), QClipboard::Selection);
                }
            });
        }

        connect(processLink, &QAction::triggered, this, [this, link]() { d->document->processAction(link); });
        return menu;
    }
    return nullptr;
}

void PageView::addSearchWithinDocumentAction(QMenu *menu, const QString &searchText)
{
    const QString squeezedText = KStringHandler::rsqueeze(searchText, searchTextPreviewLength);
    QAction *action = new QAction(i18n("Search for '%1' in this document", squeezedText.simplified()), menu);
    action->setIcon(QIcon::fromTheme(QStringLiteral("document-preview")));
    connect(action, &QAction::triggered, this, [this, searchText] { Q_EMIT triggerSearch(searchText); });
    menu->addAction(action);
}

void PageView::updateSmoothScrollAnimationSpeed()
{
    // If it's turned off in Okular's own settings, don't bother to look at the
    // global settings
    if (!Okular::Settings::smoothScrolling()) {
        d->currentShortScrollDuration = 0;
        d->currentLongScrollDuration = 0;
        return;
    }

    // If we are using smooth scrolling, scale the speed of the animated
    // transitions according to the global animation speed setting
    KConfigGroup kdeglobalsConfig = KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("KDE"));
    const qreal globalAnimationScale = qMax(0.0, kdeglobalsConfig.readEntry("AnimationDurationFactor", 1.0));
    d->currentShortScrollDuration = d->baseShortScrollDuration * globalAnimationScale;
    d->currentLongScrollDuration = d->baseLongScrollDuration * globalAnimationScale;
}

bool PageView::getContinuousMode() const
{
    return d->aViewContinuous ? d->aViewContinuous->isChecked() : Okular::Settings::viewContinuous();
}

void PageView::zoomWithFixedCenter(PageView::ZoomMode newZoomMode, QPointF zoomCenter, float newZoom)
{
    const Okular::DocumentViewport &vp = d->document->viewport();
    Q_ASSERT(vp.pageNumber >= 0);

    // determine the page below zoom center
    const QPoint contentPos = contentAreaPoint(zoomCenter.toPoint());
    const PageViewItem *page = pickItemOnPoint(contentPos.x(), contentPos.y());
    const int hScrollBarMaximum = horizontalScrollBar()->maximum();
    const int vScrollBarMaximum = verticalScrollBar()->maximum();

    // if the zoom center is not over a page, use viewport page number
    if (!page) {
        page = d->items[vp.pageNumber];
    }

    const QRect beginGeometry = page->croppedGeometry();

    QPoint offset {beginGeometry.left(), beginGeometry.top()};

    const QPointF oldScroll = contentAreaPosition() - offset;

    d->blockPixmapsRequest = true;
    if (newZoom) {
        d->zoomFactor = newZoom;
    }

    updateZoom(newZoomMode);
    d->blockPixmapsRequest = false;

    const QRect afterGeometry = page->croppedGeometry();
    const double vpZoomY = (double)afterGeometry.height() / (double)beginGeometry.height();
    const double vpZoomX = (double)afterGeometry.width() / (double)beginGeometry.width();

    QPointF newScroll;
    // The calculation for newScroll is taken from Gwenview class Abstractimageview::setZoom
    newScroll.setY(vpZoomY * (oldScroll.y() + zoomCenter.y()) - (zoomCenter.y()));
    newScroll.setX(vpZoomX * (oldScroll.x() + zoomCenter.x()) - (zoomCenter.x()));

    // add the remaining scroll from the previous zoom event
    newScroll.setY(newScroll.y() + d->remainingScroll.y() * vpZoomY);
    newScroll.setX(newScroll.x() + d->remainingScroll.x() * vpZoomX);

    // adjust newScroll to the new margins after zooming
    offset = QPoint {afterGeometry.left(), afterGeometry.top()};
    newScroll += offset;

    // adjust newScroll for appear and disappear of the scrollbars
    if (Okular::Settings::showScrollBars()) {
        if (hScrollBarMaximum == 0 && horizontalScrollBar()->maximum() > 0) {
            newScroll.setY(newScroll.y() - (horizontalScrollBar()->height() / 2.0));
        }

        if (hScrollBarMaximum > 0 && horizontalScrollBar()->maximum() == 0) {
            newScroll.setY(newScroll.y() + (horizontalScrollBar()->height() / 2.0));
        }

        if (vScrollBarMaximum == 0 && verticalScrollBar()->maximum() > 0) {
            newScroll.setX(newScroll.x() - (verticalScrollBar()->width() / 2.0));
        }

        if (vScrollBarMaximum > 0 && verticalScrollBar()->maximum() == 0) {
            newScroll.setX(newScroll.x() + (verticalScrollBar()->width() / 2.0));
        }
    }

    const int newScrollX = std::round(newScroll.x());
    const int newScrollY = std::round(newScroll.y());
    scrollTo(newScrollX, newScrollY, false);

    viewport()->setUpdatesEnabled(true);
    viewport()->update();

    // test if target scroll position was reached, if not save
    // the difference in d->remainingScroll for later use
    const QPointF diffF = newScroll - contentAreaPosition();
    if (abs(diffF.x()) < 0.5 && abs(diffF.y()) < 0.5) {
        // scroll target reached set d->remainingScroll to 0.0
        d->remainingScroll = QPointF(0.0, 0.0);
    } else {
        d->remainingScroll = diffF;
    }
}

// BEGIN private SLOTS
void PageView::slotRelayoutPages()
// called by: notifySetup, viewportResizeEvent, slotViewMode, slotContinuousToggled, updateZoom
{
    // set an empty container if we have no pages
    const int pageCount = d->items.count();
    if (pageCount < 1) {
        return;
    }

    int viewportWidth = viewport()->width(), viewportHeight = viewport()->height(), fullWidth = 0, fullHeight = 0;

    // handle the 'center first page in row' stuff
    const bool facing = Okular::Settings::viewMode() == Okular::Settings::EnumViewMode::Facing && pageCount > 1;
    const bool facingCentered = Okular::Settings::viewMode() == Okular::Settings::EnumViewMode::FacingFirstCentered || (Okular::Settings::viewMode() == Okular::Settings::EnumViewMode::Facing && pageCount == 1);
    const bool overrideCentering = facingCentered && pageCount < 3;
    const bool centerFirstPage = facingCentered && !overrideCentering;
    const bool facingPages = facing || centerFirstPage;
    const bool centerLastPage = centerFirstPage && pageCount % 2 == 0;
    const bool continuousView = getContinuousMode();
    const int nCols = overrideCentering ? 1 : viewColumns();
    const bool singlePageViewMode = Okular::Settings::viewMode() == Okular::Settings::EnumViewMode::Single;
    const int columnWidthMargin = d->pageOrganizerMode ? 74 : kcolWidthMargin;
    const int rowHeightMargin = d->pageOrganizerMode ? 58 : krowHeightMargin;

    if (d->aFitWindowToPage) {
        d->aFitWindowToPage->setEnabled(!continuousView && singlePageViewMode);
    }

    // set all items geometry and resize contents. handle 'continuous' and 'single' modes separately

    const PageViewItem *currentItem = d->items[qMax(0, (int)d->document->currentPage())];

    // Here we find out column's width and row's height to compute a table
    // so we can place widgets 'centered in virtual cells'.
    const int nRows = (int)ceil((float)(centerFirstPage ? (pageCount + nCols - 1) : pageCount) / (float)nCols);

    int *colWidth = new int[nCols], *rowHeight = new int[nRows], cIdx = 0, rIdx = 0;
    for (int i = 0; i < nCols; i++) {
        colWidth[i] = viewportWidth / nCols;
    }
    for (int i = 0; i < nRows; i++) {
        rowHeight[i] = 0;
    }
    // handle the 'centering on first row' stuff
    if (centerFirstPage) {
        cIdx += nCols - 1;
    }

    // 1) find the maximum columns width and rows height for a grid in
    // which each page must well-fit inside a cell
    for (PageViewItem *item : std::as_const(d->items)) {
        // update internal page size (leaving a little margin in case of Fit* modes)
        updateItemSize(item, colWidth[cIdx] - columnWidthMargin, viewportHeight - rowHeightMargin);
        // find row's maximum height and column's max width
        if (!d->pageOrganizerMode && item->croppedWidth() + columnWidthMargin > colWidth[cIdx]) {
            colWidth[cIdx] = item->croppedWidth() + columnWidthMargin;
        }
        if (item->croppedHeight() + rowHeightMargin > rowHeight[rIdx]) {
            rowHeight[rIdx] = item->croppedHeight() + rowHeightMargin;
        }
        // handle the 'centering on first row' stuff
        // update col/row indices
        if (++cIdx == nCols) {
            cIdx = 0;
            rIdx++;
        }
    }

    const int pageRowIdx = ((centerFirstPage ? nCols - 1 : 0) + currentItem->pageNumber()) / nCols;

    // 2) compute full size
    for (int i = 0; i < nCols; i++) {
        fullWidth += colWidth[i];
    }
    if (continuousView) {
        for (int i = 0; i < nRows; i++) {
            fullHeight += rowHeight[i];
        }
    } else {
        fullHeight = rowHeight[pageRowIdx];
    }

    // 3) arrange widgets inside cells (and refine fullHeight if needed)
    int insertX = 0, insertY = fullHeight < viewportHeight ? (viewportHeight - fullHeight) / 2 : 0;
    const int origInsertY = insertY;
    cIdx = 0;
    rIdx = 0;
    if (centerFirstPage) {
        cIdx += nCols - 1;
        for (int i = 0; i < cIdx; ++i) {
            insertX += colWidth[i];
        }
    }
    for (PageViewItem *item : std::as_const(d->items)) {
        int cWidth = colWidth[cIdx], rHeight = rowHeight[rIdx];
        if (continuousView || rIdx == pageRowIdx) {
            const bool reallyDoCenterFirst = item->pageNumber() == 0 && centerFirstPage;
            const bool reallyDoCenterLast = item->pageNumber() == pageCount - 1 && centerLastPage;
            int actualX = 0;
            if (reallyDoCenterFirst || reallyDoCenterLast) {
                // page is centered across entire viewport
                actualX = (fullWidth - item->croppedWidth()) / 2;
            } else if (facingPages) {
                if (Okular::Settings::rtlReadingDirection()) {
                    // RTL reading mode
                    actualX = ((centerFirstPage && item->pageNumber() % 2 == 0) || (!centerFirstPage && item->pageNumber() % 2 == 1)) ? (fullWidth / 2) - item->croppedWidth() - 1 : (fullWidth / 2) + 1;
                } else {
                    // page edges 'touch' the center of the viewport
                    actualX = ((centerFirstPage && item->pageNumber() % 2 == 1) || (!centerFirstPage && item->pageNumber() % 2 == 0)) ? (fullWidth / 2) - item->croppedWidth() - 1 : (fullWidth / 2) + 1;
                }
            } else {
                // page is centered within its virtual column
                // actualX = insertX + (cWidth - item->croppedWidth()) / 2;
                if (Okular::Settings::rtlReadingDirection()) {
                    actualX = fullWidth - insertX - cWidth + ((cWidth - item->croppedWidth()) / 2);
                } else {
                    actualX = insertX + (cWidth - item->croppedWidth()) / 2;
                }
            }
            item->moveTo(actualX, (continuousView ? insertY : origInsertY) + (rHeight - item->croppedHeight()) / 2);
            item->setVisible(true);
        } else {
            item->moveTo(0, 0);
            item->setVisible(false);
        }
        item->setFormWidgetsVisible(!d->pageOrganizerMode && !d->pdfEditMode && d->m_formsVisible);
        for (VideoWidget *videoWidget : item->videoWidgets()) {
            videoWidget->setVisible(!d->pageOrganizerMode && !d->pdfEditMode);
        }
        // advance col/row index
        insertX += cWidth;
        if (++cIdx == nCols) {
            cIdx = 0;
            rIdx++;
            insertX = 0;
            insertY += rHeight;
        }
#ifdef PAGEVIEW_DEBUG
        qWarning() << "updating size for pageno" << item->pageNumber() << "cropped" << item->croppedGeometry() << "uncropped" << item->uncroppedGeometry();
#endif
    }

    delete[] colWidth;
    delete[] rowHeight;

    // 3) reset dirty state
    d->dirtyLayout = false;

    // 4) update scrollview's contents size and recenter view
    bool wasUpdatesEnabled = viewport()->updatesEnabled();
    if (fullWidth != contentAreaWidth() || fullHeight != contentAreaHeight()) {
        const Okular::DocumentViewport vp = d->document->viewport();
        // disable updates and resize the viewportContents
        if (wasUpdatesEnabled) {
            viewport()->setUpdatesEnabled(false);
        }
        resizeContentArea(QSize(fullWidth, fullHeight));
        // restore previous viewport if defined and updates enabled
        if (wasUpdatesEnabled && !d->pinchZoomActive) {
            if (vp.pageNumber >= 0) {
                int prevX = horizontalScrollBar()->value(), prevY = verticalScrollBar()->value();

                const QPoint centerPos = viewportToContentArea(vp);
                center(centerPos.x(), centerPos.y());

                // center() usually moves the viewport, that requests pixmaps too.
                // if that doesn't happen we have to request them by hand
                if (prevX == horizontalScrollBar()->value() && prevY == verticalScrollBar()->value()) {
                    slotRequestVisiblePixmaps();
                }
            }
            // or else go to center page
            else {
                center(fullWidth / 2, 0);
            }
            viewport()->setUpdatesEnabled(true);
        }
    } else {
        slotRequestVisiblePixmaps();
    }

    // 5) update the whole viewport if updated enabled
    if (wasUpdatesEnabled && !d->pinchZoomActive) {
        viewport()->update();
    }
}

void PageView::delayedResizeEvent()
{
    // If we already got here we don't need to execute the timer slot again
    d->delayResizeEventTimer->stop();
    slotRelayoutPages();
    slotRequestVisiblePixmaps();
}

static void slotRequestPreloadPixmap(PageView *pageView, const PageViewItem *i, const QRect expandedViewportRect, QList<Okular::PixmapRequest *> *requestedPixmaps)
{
    Okular::NormalizedRect preRenderRegion;
    const QRect intersectionRect = expandedViewportRect.intersected(i->croppedGeometry());
    if (!intersectionRect.isEmpty()) {
        preRenderRegion = Okular::NormalizedRect(intersectionRect.translated(-i->uncroppedGeometry().topLeft()), i->uncroppedWidth(), i->uncroppedHeight());
    }

    // request the pixmap if not already present
    if (!i->page()->hasPixmap(pageView, i->uncroppedWidth(), i->uncroppedHeight(), preRenderRegion) && i->uncroppedWidth() > 0) {
        Okular::PixmapRequest::PixmapRequestFeatures requestFeatures = Okular::PixmapRequest::Preload;
        requestFeatures |= Okular::PixmapRequest::Asynchronous;
        const bool pageHasTilesManager = i->page()->hasTilesManager(pageView);
        if (pageHasTilesManager && !preRenderRegion.isNull()) {
            Okular::PixmapRequest *p = new Okular::PixmapRequest(pageView, i->pageNumber(), i->uncroppedWidth(), i->uncroppedHeight(), pageView->devicePixelRatioF(), PAGEVIEW_PRELOAD_PRIO, requestFeatures);
            requestedPixmaps->push_back(p);

            p->setNormalizedRect(preRenderRegion);
            p->setTile(true);
        } else if (!pageHasTilesManager) {
            Okular::PixmapRequest *p = new Okular::PixmapRequest(pageView, i->pageNumber(), i->uncroppedWidth(), i->uncroppedHeight(), pageView->devicePixelRatioF(), PAGEVIEW_PRELOAD_PRIO, requestFeatures);
            requestedPixmaps->push_back(p);
            p->setNormalizedRect(preRenderRegion);
        }
    }
}

void PageView::slotRequestVisiblePixmaps(int newValue)
{
    // if requests are blocked (because raised by an unwanted event), exit
    if (d->blockPixmapsRequest) {
        return;
    }

    // precalc view limits for intersecting with page coords inside the loop
    const bool isEvent = newValue != -1 && !d->blockViewport;
    const QRectF viewportRect(horizontalScrollBar()->value(), verticalScrollBar()->value(), viewport()->width(), viewport()->height());
    const QRectF viewportRectAtZeroZero(0, 0, viewport()->width(), viewport()->height());

    // some variables used to determine the viewport
    int nearPageNumber = -1;
    const double viewportCenterX = (viewportRect.left() + viewportRect.right()) / 2.0;
    const double viewportCenterY = (viewportRect.top() + viewportRect.bottom()) / 2.0;
    double focusedX = 0.5, focusedY = 0.0, minDistance = -1.0;
    // Margin (in pixels) around the viewport to preload
    const int pixelsToExpand = 512;

    // iterate over all items
    d->visibleItems.clear();
    QList<Okular::PixmapRequest *> requestedPixmaps;
    QList<Okular::VisiblePageRect *> visibleRects;
    for (PageViewItem *i : std::as_const(d->items)) {
        const QSet<FormWidgetIface *> formWidgetsList = i->formWidgets();
        for (FormWidgetIface *fwi : formWidgetsList) {
            Okular::NormalizedRect r = fwi->rect();
            fwi->moveTo(qRound(i->uncroppedGeometry().left() + i->uncroppedWidth() * r.left) + 1 - viewportRect.left(), qRound(i->uncroppedGeometry().top() + i->uncroppedHeight() * r.top) + 1 - viewportRect.top());
        }
        const QHash<const Okular::Movie *, VideoWidget *> videoWidgets = i->videoWidgets();
        for (VideoWidget *vw : videoWidgets) {
            const Okular::NormalizedRect r = vw->normGeometry();
            vw->move(qRound(i->uncroppedGeometry().left() + i->uncroppedWidth() * r.left) + 1 - viewportRect.left(), qRound(i->uncroppedGeometry().top() + i->uncroppedHeight() * r.top) + 1 - viewportRect.top());

            if (vw->isPlaying() && viewportRectAtZeroZero.intersected(vw->geometry()).isEmpty()) {
                vw->stop();
                vw->pageLeft();
            }
        }

        if (!i->isVisible()) {
            continue;
        }
#ifdef PAGEVIEW_DEBUG
        qWarning() << "checking page" << i->pageNumber();
        qWarning().nospace() << "viewportRect is " << viewportRect << ", page item is " << i->croppedGeometry() << " intersect : " << viewportRect.intersects(i->croppedGeometry());
#endif
        // if the item doesn't intersect the viewport, skip it
        QRectF intersectionRect = viewportRect.intersected(i->croppedGeometry());
        if (intersectionRect.isEmpty()) {
            continue;
        }

        // add the item to the 'visible list'
        d->visibleItems.push_back(i);

        intersectionRect.translate(-i->uncroppedGeometry().topLeft());
        const Okular::NormalizedRect normRect(intersectionRect.left() / i->uncroppedWidth(), intersectionRect.top() / i->uncroppedHeight(), intersectionRect.right() / i->uncroppedWidth(), intersectionRect.bottom() / i->uncroppedHeight());

        Okular::VisiblePageRect *vItem = new Okular::VisiblePageRect(i->pageNumber(), normRect);
        visibleRects.push_back(vItem);
#ifdef PAGEVIEW_DEBUG
        qWarning() << "checking for pixmap for page" << i->pageNumber() << "=" << i->page()->hasPixmap(this, i->uncroppedWidth(), i->uncroppedHeight());
        qWarning() << "checking for text for page" << i->pageNumber() << "=" << i->page()->hasTextPage();
#endif

        Okular::NormalizedRect expandedVisibleRect = vItem->rect;
        if (i->page()->hasTilesManager(this) && Okular::Settings::memoryLevel() != Okular::Settings::EnumMemoryLevel::Low) {
            double rectMargin = pixelsToExpand / (double)i->uncroppedHeight();
            expandedVisibleRect.left = qMax(0.0, vItem->rect.left - rectMargin);
            expandedVisibleRect.top = qMax(0.0, vItem->rect.top - rectMargin);
            expandedVisibleRect.right = qMin(1.0, vItem->rect.right + rectMargin);
            expandedVisibleRect.bottom = qMin(1.0, vItem->rect.bottom + rectMargin);
        }

        // if the item has not the right pixmap, add a request for it
        if (!i->page()->hasPixmap(this, i->uncroppedWidth(), i->uncroppedHeight(), expandedVisibleRect)) {
#ifdef PAGEVIEW_DEBUG
            qWarning() << "rerequesting visible pixmaps for page" << i->pageNumber() << "!";
#endif
            Okular::PixmapRequest *p = new Okular::PixmapRequest(this, i->pageNumber(), i->uncroppedWidth(), i->uncroppedHeight(), devicePixelRatioF(), PAGEVIEW_PRIO, Okular::PixmapRequest::Asynchronous);
            requestedPixmaps.push_back(p);

            if (i->page()->hasTilesManager(this)) {
                p->setNormalizedRect(expandedVisibleRect);
                p->setTile(true);
            } else {
                p->setNormalizedRect(vItem->rect);
            }
        }

        // look for the item closest to viewport center and the relative
        // position between the item and the viewport center
        if (isEvent) {
            const QRect &geometry = i->croppedGeometry();
            // compute distance between item center and viewport center (slightly moved left)
            const double distance = hypot((geometry.left() + geometry.right()) / 2.0 - (viewportCenterX - 4), (geometry.top() + geometry.bottom()) / 2.0 - viewportCenterY);
            if (distance >= minDistance && nearPageNumber != -1) {
                continue;
            }
            nearPageNumber = i->pageNumber();
            minDistance = distance;
            if (geometry.height() > 0 && geometry.width() > 0) {
                // Compute normalized coordinates w.r.t. cropped page
                focusedX = (viewportCenterX - (double)geometry.left()) / (double)geometry.width();
                focusedY = (viewportCenterY - (double)geometry.top()) / (double)geometry.height();
                // Convert to normalized coordinates w.r.t. full page (no-op if not cropped)
                focusedX = i->crop().left + focusedX * i->crop().width();
                focusedY = i->crop().top + focusedY * i->crop().height();
            }
        }
    }

    if (d->pdfEditMode) {
        inspectVisiblePdfEditObjects();
    }

    // if preloading is enabled, add the pages before and after in preloading
    if (!d->visibleItems.isEmpty() && Okular::SettingsCore::memoryLevel() != Okular::SettingsCore::EnumMemoryLevel::Low) {
        // as the requests are done in the order as they appear in the list,
        // request first the next page and then the previous

        int pagesToPreload = viewColumns();

        // if the greedy option is set, preload all pages
        if (Okular::SettingsCore::memoryLevel() == Okular::SettingsCore::EnumMemoryLevel::Greedy) {
            pagesToPreload = d->items.count();
        }

        const QRectF adjustedViewportRect = viewportRect.adjusted(0, -pixelsToExpand, 0, pixelsToExpand);
        const QRect expandedViewportRect(adjustedViewportRect.x(), adjustedViewportRect.y(), adjustedViewportRect.width(), adjustedViewportRect.height());

        for (int j = 1; j <= pagesToPreload; j++) {
            // add the page after the 'visible series' in preload
            const int tailRequest = d->visibleItems.last()->pageNumber() + j;
            if (tailRequest < (int)d->items.count()) {
                slotRequestPreloadPixmap(this, d->items[tailRequest], expandedViewportRect, &requestedPixmaps);
            }

            // add the page before the 'visible series' in preload
            const int headRequest = d->visibleItems.first()->pageNumber() - j;
            if (headRequest >= 0) {
                slotRequestPreloadPixmap(this, d->items[headRequest], expandedViewportRect, &requestedPixmaps);
            }

            // stop if we've already reached both ends of the document
            if (headRequest < 0 && tailRequest >= (int)d->items.count()) {
                break;
            }
        }
    }

    // send requests to the document
    if (!requestedPixmaps.isEmpty()) {
        d->document->requestPixmaps(requestedPixmaps);
    }
    // if this functions was invoked by viewport events, send update to document
    if (isEvent && nearPageNumber != -1) {
        // determine the document viewport
        Okular::DocumentViewport newViewport(nearPageNumber);
        newViewport.rePos.enabled = true;
        newViewport.rePos.normalizedX = focusedX;
        newViewport.rePos.normalizedY = focusedY;
        // set the viewport to other observers
        // do not update history if the viewport is autoscrolling
        d->document->setViewport(newViewport, this, false, d->scroller->state() != QScroller::Scrolling);
    }
    d->document->setVisiblePageRects(visibleRects, this);
}

void PageView::slotAutoScroll()
{
    // the first time create the timer
    if (!d->autoScrollTimer) {
        d->autoScrollTimer = new QTimer(this);
        d->autoScrollTimer->setSingleShot(true);
        connect(d->autoScrollTimer, &QTimer::timeout, this, &PageView::slotAutoScroll);
    }

    // if scrollIncrement is zero, stop the timer
    if (!d->scrollIncrement) {
        d->autoScrollTimer->stop();
        return;
    }

    // compute delay between timer ticks and scroll amount per tick
    int index = abs(d->scrollIncrement) - 1; // 0..9
    const int scrollDelay[10] = {200, 100, 50, 30, 20, 30, 25, 20, 30, 20};
    const int scrollOffset[10] = {1, 1, 1, 1, 1, 2, 2, 2, 4, 4};
    d->autoScrollTimer->start(scrollDelay[index]);
    int delta = d->scrollIncrement > 0 ? scrollOffset[index] : -scrollOffset[index];
    d->scroller->scrollTo(d->scroller->finalPosition() + QPoint(0, delta), scrollDelay[index]);
}

void PageView::slotDragScroll()
{
    scrollTo(horizontalScrollBar()->value() + d->dragScrollVector.x(), verticalScrollBar()->value() + d->dragScrollVector.y());
    QPoint p = contentAreaPosition() + viewport()->mapFromGlobal(QCursor::pos());
    if (d->pageOrganizerMode && d->pageOrganizerMarqueeSelecting) {
        updatePageOrganizerMarqueeSelection(p);
        return;
    }
    updateSelection(p);
}

void PageView::slotShowWelcome()
{
    // show initial welcome text
    d->messageWindow->display(i18n("Welcome"), QString(), PageViewMessage::Info, 2000);
}

void PageView::slotShowSizeAllCursor()
{
    setCursor(Qt::SizeAllCursor);
}

void PageView::slotHandleWebShortcutAction()
{
    QAction *action = qobject_cast<QAction *>(sender());

    if (action) {
        KUriFilterData filterData(action->data().toString());

        if (KUriFilter::self()->filterSearchUri(filterData, KUriFilter::WebShortcutFilter)) {
            QDesktopServices::openUrl(filterData.uri());
        }
    }
}

void PageView::slotConfigureWebShortcuts()
{
    auto *job = new KIO::CommandLauncherJob(QStringLiteral("kcmshell6"), QStringList() << QStringLiteral("webshortcuts"));
    job->start();
}

void PageView::slotZoom()
{
    if (!d->aZoom->selectableActionGroup()->isEnabled()) {
        return;
    }

    setFocus();
    updateZoom(ZoomFixed);
}

void PageView::slotZoomIn()
{
    updateZoom(ZoomIn);
}

void PageView::slotZoomOut()
{
    updateZoom(ZoomOut);
}

void PageView::slotZoomActual()
{
    updateZoom(ZoomActual);
}

void PageView::slotFitToWidthToggled(bool on)
{
    if (on) {
        updateZoom(ZoomFitWidth);
    }
}

void PageView::slotFitToPageToggled(bool on)
{
    if (on) {
        updateZoom(ZoomFitPage);
    }
}

void PageView::slotAutoFitToggled(bool on)
{
    if (on) {
        updateZoom(ZoomFitAuto);
    }
}

void PageView::slotViewMode(QAction *action)
{
    const int nr = action->data().toInt();
    if ((int)Okular::Settings::viewMode() != nr) {
        Okular::Settings::setViewMode(nr);
        Okular::Settings::self()->save();
        if (d->document->pages() > 0) {
            slotRelayoutPages();
        }
    }
}

void PageView::slotContinuousToggled()
{
    if (d->document->pages() > 0) {
        slotRelayoutPages();
    }
}

void PageView::slotReadingDirectionToggled(bool leftToRight)
{
    Okular::Settings::setRtlReadingDirection(leftToRight);
    Okular::Settings::self()->save();
}

void PageView::slotUpdateReadingDirectionAction()
{
    d->aReadingDirection->setChecked(Okular::Settings::rtlReadingDirection());
}

void PageView::slotSetMouseNormal()
{
    d->mouseMode = Okular::Settings::EnumMouseMode::Browse;
    Okular::Settings::setMouseMode(d->mouseMode);
    // hide the messageWindow
    d->messageWindow->hide();
    // force an update of the cursor
    updateCursor();
    Okular::Settings::self()->save();
    if (d->annotator) {
        d->annotator->detachAnnotation();
    }
}

void PageView::slotSetMouseZoom()
{
    d->mouseMode = Okular::Settings::EnumMouseMode::Zoom;
    Okular::Settings::setMouseMode(d->mouseMode);
    // change the text in messageWindow (and show it if hidden)
    d->messageWindow->display(i18n("Select zooming area. Right-click to zoom out."), QString(), PageViewMessage::Info, -1);
    // force an update of the cursor
    updateCursor();
    Okular::Settings::self()->save();
    if (d->annotator) {
        d->annotator->detachAnnotation();
    }
}

void PageView::slotSetMouseMagnifier()
{
    d->mouseMode = Okular::Settings::EnumMouseMode::Magnifier;
    Okular::Settings::setMouseMode(d->mouseMode);
    d->messageWindow->display(i18n("Click to see the magnified view."), QString());

    // force an update of the cursor
    updateCursor();
    Okular::Settings::self()->save();
    if (d->annotator) {
        d->annotator->detachAnnotation();
    }
}

void PageView::slotSetMouseSelect()
{
    d->mouseMode = Okular::Settings::EnumMouseMode::RectSelect;
    Okular::Settings::setMouseMode(d->mouseMode);
    // change the text in messageWindow (and show it if hidden)
    d->messageWindow->display(i18n("Draw a rectangle around the text/graphics to copy."), QString(), PageViewMessage::Info, -1);
    // force an update of the cursor
    updateCursor();
    Okular::Settings::self()->save();
    if (d->annotator) {
        d->annotator->detachAnnotation();
    }
}

void PageView::slotSetMouseTextSelect()
{
    d->mouseMode = Okular::Settings::EnumMouseMode::TextSelect;
    Okular::Settings::setMouseMode(d->mouseMode);
    // change the text in messageWindow (and show it if hidden)
    d->messageWindow->display(i18n("Select text"), QString(), PageViewMessage::Info, -1);
    // force an update of the cursor
    updateCursor();
    Okular::Settings::self()->save();
    if (d->annotator) {
        d->annotator->detachAnnotation();
    }
}

void PageView::slotSetMouseTableSelect()
{
    d->mouseMode = Okular::Settings::EnumMouseMode::TableSelect;
    Okular::Settings::setMouseMode(d->mouseMode);
    // change the text in messageWindow (and show it if hidden)
    d->messageWindow->display(i18n("Draw a rectangle around the table, then click near edges to divide up; press Esc to clear."), QString(), PageViewMessage::Info, -1);
    // force an update of the cursor
    updateCursor();
    Okular::Settings::self()->save();
    if (d->annotator) {
        d->annotator->detachAnnotation();
    }
}

void PageView::showNoSigningCertificatesDialog(bool nonDateValidCerts)
{
    Okular::KleopatraIntegration kleo(document());
    if (nonDateValidCerts) {
        if (kleo.kleopatraIntegrationActive()) {
            auto result = KMessageBox::questionTwoActions(this,
                                                          i18n("All your signing certificates are invalid. In case signing worked before, please check their validity dates."),
                                                          i18n("No valid certificates"),
                                                          KGuiItem(i18n("Open Certificate Manager")),
                                                          KStandardGuiItem::cancel());
            if (result == KMessageBox::PrimaryAction) {
                kleo.launchKleopatra(window()->windowHandle());
            }
        } else {
            KMessageBox::information(this, i18n("All your signing certificates are invalid. In case signing worked before, please check their validity dates."));
        }
    } else {
        if (kleo.kleopatraIntegrationActive()) {
            auto result = KMessageBox::questionTwoActions(this,
                                                          i18n("There are no available signing certificates.<br/>Launch Certificate Manager to import or manage certificates<br/>For more information, please see the section about <a "
                                                               "href=\"%1\">Adding Digital Signatures</a> in the manual.",
                                                               QStringLiteral("help:/okular/signatures.html#adding_digital_signatures")),
                                                          i18n("No certificates found"),
                                                          KGuiItem(i18n("Open Certificate Manager")),
                                                          KStandardGuiItem::cancel(),
                                                          QString {},
                                                          KMessageBox::Notify | KMessageBox::AllowLink);
            if (result == KMessageBox::PrimaryAction) {
                kleo.launchKleopatra(window()->windowHandle());
            }
        } else {
            KMessageBox::information(this,
                                     i18n("There are no available signing certificates.<br/>For more information, please see the section about <a href=\"%1\">Adding Digital Signatures</a> in the manual.",
                                          QStringLiteral("help:/okular/signatures.html#adding_digital_signatures")),
                                     i18n("No certificates found"),
                                     QString(),
                                     KMessageBox::Notify | KMessageBox::AllowLink);
        }
    }
}

Okular::Document *PageView::document() const
{
    return d->document;
}

#if HAVE_NEW_SIGNATURE_API
void PageView::startSigning(Okular::SignatureAnnotation *signatureAnnotation)
{
    d->signatureAnnotation = signatureAnnotation;
    Q_EMIT signingStarted();
}
#endif

void PageView::slotSignature()
{
    if (!d->document->isHistoryClean()) {
        KMessageBox::information(this, i18n("You have unsaved changes. Please save the document before signing it."));
        return;
    }

    const Okular::CertificateStore *certStore = d->document->certificateStore();
    bool userCancelled, nonDateValidCerts;
    const QList<Okular::CertificateInfo> &certs = certStore->signingCertificatesForNow(&userCancelled, &nonDateValidCerts);
    if (userCancelled) {
        return;
    }

    if (certs.isEmpty()) {
        showNoSigningCertificatesDialog(nonDateValidCerts);
        return;
    }

    auto signInfo = SignaturePartUtils::getCertificateAndPasswordForSigning(this, d->document, SignaturePartUtils::SigningInformationOption::BackgroundImage);
    if (!signInfo) {
        return;
    }

    d->signingInfo = std::move(*signInfo);

    d->messageWindow->display(i18n("Draw a rectangle to insert the signature field"), QString(), PageViewMessage::Info, -1);

    d->annotator->startSigning(&d->signingInfo);

    // force an update of the cursor
    updateCursor();
    Okular::Settings::self()->save();
}

void PageView::slotAutoScrollUp()
{
    if (d->scrollIncrement < -9) {
        return;
    }
    d->scrollIncrement--;
    slotAutoScroll();
    setFocus();
}

void PageView::slotAutoScrollDown()
{
    if (d->scrollIncrement > 9) {
        return;
    }
    d->scrollIncrement++;
    slotAutoScroll();
    setFocus();
}

void PageView::slotScrollUp(int nSteps)
{
    if (verticalScrollBar()->value() > verticalScrollBar()->minimum()) {
        if (nSteps) {
            d->scroller->scrollTo(d->scroller->finalPosition() + QPoint(0, -100 * nSteps), d->currentShortScrollDuration);
        } else {
            if (d->scroller->finalPosition().y() > verticalScrollBar()->minimum()) {
                d->scroller->scrollTo(d->scroller->finalPosition() + QPoint(0, -(1 - Okular::Settings::scrollOverlap() / 100.0) * viewport()->height()), d->currentLongScrollDuration);
            }
        }
    } else if (!getContinuousMode() && d->document->currentPage() > 0) {
        // Since we are in single page mode and at the top of the page, go to previous page.
        // setViewport() is more optimized than document->setPrevPage and then move view to bottom.
        Okular::DocumentViewport newViewport = d->document->viewport();
        newViewport.pageNumber -= viewColumns();
        if (newViewport.pageNumber < 0) {
            newViewport.pageNumber = 0;
        }
        newViewport.rePos.enabled = true;
        newViewport.rePos.normalizedY = 1.0;
        d->document->setViewport(newViewport);
    }
}

void PageView::slotScrollDown(int nSteps)
{
    if (verticalScrollBar()->value() < verticalScrollBar()->maximum()) {
        if (nSteps) {
            d->scroller->scrollTo(d->scroller->finalPosition() + QPoint(0, 100 * nSteps), d->currentShortScrollDuration);
        } else {
            if (d->scroller->finalPosition().y() < verticalScrollBar()->maximum()) {
                d->scroller->scrollTo(d->scroller->finalPosition() + QPoint(0, (1 - Okular::Settings::scrollOverlap() / 100.0) * viewport()->height()), d->currentLongScrollDuration);
            }
        }
    } else if (!getContinuousMode() && (int)d->document->currentPage() < d->items.count() - 1) {
        // Since we are in single page mode and at the bottom of the page, go to next page.
        // setViewport() is more optimized than document->setNextPage and then move view to top
        Okular::DocumentViewport newViewport = d->document->viewport();
        newViewport.pageNumber += viewColumns();
        if (newViewport.pageNumber >= (int)d->items.count()) {
            newViewport.pageNumber = d->items.count() - 1;
        }
        newViewport.rePos.enabled = true;
        newViewport.rePos.normalizedY = 0.0;
        d->document->setViewport(newViewport);
    }
}

void PageView::slotRotateClockwise()
{
    int id = ((int)d->document->rotation() + 1) % 4;
    d->document->setRotation(id);
}

void PageView::slotRotateCounterClockwise()
{
    int id = ((int)d->document->rotation() + 3) % 4;
    d->document->setRotation(id);
}

void PageView::slotRotateOriginal()
{
    d->document->setRotation(0);
}

// Enforce mutual-exclusion between trim modes
// Each mode is uniquely identified by a single value
// From Okular::Settings::EnumTrimMode
void PageView::updateTrimMode(int except_id)
{
    const QList<QAction *> trimModeActions = d->aTrimMode->menu()->actions();
    for (QAction *trimModeAction : trimModeActions) {
        if (trimModeAction->data().toInt() != except_id) {
            trimModeAction->setChecked(false);
        }
    }
}

bool PageView::mouseReleaseOverLink(const Okular::ObjectRect *rect) const
{
    if (rect) {
        // handle click over a link
        const Okular::Action *action = static_cast<const Okular::Action *>(rect->object());
        d->document->processAction(action);
        return true;
    }
    return false;
}

void PageView::slotTrimMarginsToggled(bool on)
{
    if (on) { // Turn off any other Trim modes
        updateTrimMode(d->aTrimMargins->data().toInt());
    }

    if (Okular::Settings::trimMargins() != on) {
        Okular::Settings::setTrimMargins(on);
        Okular::Settings::self()->save();
        if (d->document->pages() > 0) {
            slotRelayoutPages();
            slotRequestVisiblePixmaps(); // TODO: slotRelayoutPages() may have done this already!
        }
    }
}

void PageView::slotTrimToSelectionToggled(bool on)
{
    if (on) { // Turn off any other Trim modes
        updateTrimMode(d->aTrimToSelection->data().toInt());

        // Change the mouse mode
        d->mouseMode = Okular::Settings::EnumMouseMode::TrimSelect;
        d->aMouseNormal->setChecked(false);

        // change the text in messageWindow (and show it if hidden)
        d->messageWindow->display(i18n("Draw a rectangle around the page area you wish to keep visible"), QString(), PageViewMessage::Info, -1);
        // force an update of the cursor
        updateCursor();
    } else {
        // toggled off while making selection
        if (Okular::Settings::EnumMouseMode::TrimSelect == d->mouseMode) {
            // clear widget selection and invalidate rect
            selectionClear();

            // When Trim selection bbox interaction is over, we should switch to another mousemode.
            if (d->aPrevAction) {
                d->aPrevAction->trigger();
                d->aPrevAction = nullptr;
            } else {
                d->aMouseNormal->trigger();
            }
        }

        d->trimBoundingBox = Okular::NormalizedRect(); // invalidate box
        if (d->document->pages() > 0) {
            slotRelayoutPages();
            slotRequestVisiblePixmaps(); // TODO: slotRelayoutPages() may have done this already!
        }
    }
}

void PageView::slotToggleForms()
{
    toggleFormWidgets(!d->m_formsVisible);
}

void PageView::slotFormChanged(int pageNumber)
{
    if (!d->refreshTimer) {
        d->refreshTimer = new QTimer(this);
        d->refreshTimer->setSingleShot(true);
        connect(d->refreshTimer, &QTimer::timeout, this, &PageView::slotRefreshPage);
    }
    d->refreshPages << pageNumber;
    int delay = 0;
    if (d->m_formsVisible) {
        delay = 1000;
    }
    d->refreshTimer->start(delay);
}

void PageView::slotRefreshPage()
{
    for (int req : std::as_const(d->refreshPages)) {
        QTimer::singleShot(0, this, [this, req] { d->document->refreshPixmaps(req); });
    }
    d->refreshPages.clear();
}

#if HAVE_SPEECH
void PageView::slotSpeakDocument()
{
    QString text;
    for (const PageViewItem *item : std::as_const(d->items)) {
        std::unique_ptr<Okular::RegularAreaRect> area = textSelectionForItem(item);
        text.append(item->page()->text(area.get()));
        text.append(QLatin1Char('\n'));
    }

    d->tts()->say(text);
}

void PageView::slotSpeakFromCurrentPage()
{
    const int currentPage = d->document->viewport().pageNumber;

    QString text;
    QList<PageViewItem *>::const_iterator dIt = d->items.constBegin(), dEnd = d->items.constEnd();

    for (dIt += currentPage; dIt != dEnd; ++dIt) {
        std::unique_ptr<Okular::RegularAreaRect> area = textSelectionForItem(*dIt);
        text.append((*dIt)->page()->text(area.get()));
        text.append(QLatin1Char('\n'));
    }

    d->tts()->say(text);
}

void PageView::slotSpeakCurrentPage()
{
    const int currentPage = d->document->viewport().pageNumber;

    const PageViewItem *item = d->items.at(currentPage);
    std::unique_ptr<Okular::RegularAreaRect> area = textSelectionForItem(item);
    const QString text = item->page()->text(area.get());

    d->tts()->say(text);
}

void PageView::slotStopSpeaks()
{
    if (!d->m_tts) {
        return;
    }

    d->m_tts->stopAllSpeechs();
}

void PageView::slotPauseResumeSpeech()
{
    if (!d->m_tts) {
        return;
    }

    d->m_tts->pauseResumeSpeech();
}

#endif

void PageView::slotAction(Okular::Action *action)
{
    d->document->processAction(action);
}

void PageView::slotMouseAction(Okular::Action *action, Okular::FormField *form, Okular::Document::MouseEventType fieldMouseEventType)
{
    if (form && action->actionType() == Okular::Action::Script) {
        d->document->processFormMouseScriptAction(action, form, fieldMouseEventType);
    } else {
        d->document->processAction(action);
    }
}

void PageView::externalKeyPressEvent(QKeyEvent *e)
{
    keyPressEvent(e);
}

#if HAVE_NEW_SIGNATURE_API
PageView::FinishSigningResult PageView::finishSigning()
{
    const QString newFilePath = SignaturePartUtils::getFileNameForNewSignedFile(this, d->document);

    if (newFilePath.isEmpty()) {
        return Cancelled;
    }

    Okular::NewSignatureData data;
    data.setCertNickname(d->signingInfo.certificate->nickName());
    data.setCertSubjectCommonName(d->signingInfo.certificate->subjectInfo(Okular::CertificateInfo::CommonName, Okular::CertificateInfo::EmptyString::TranslatedNotAvailable));
    data.setPassword(d->signingInfo.certificatePassword);
    data.setDocumentPassword(d->signingInfo.documentPassword);
    data.setReason(d->signingInfo.reason);
    data.setLocation(d->signingInfo.location);
    data.setLeftFontSize(d->signatureAnnotation->leftFontSize());
    data.setFontSize(d->signatureAnnotation->fontSize());

    std::pair<Okular::SigningResult, QString> result = d->signatureAnnotation->sign(data, newFilePath);
    switch (result.first) {
    case Okular::SigningSuccess: {
        Q_EMIT requestOpenNewlySignedFile(newFilePath, d->signatureAnnotation->page() + 1);
        return Success;
    }
    case Okular::FieldAlreadySigned: // We should not end up here
    case Okular::KeyMissing:         // unless the user modified the key store after opening the dialog, this should not happen
    case Okular::InternalSigningError:
        KMessageBox::detailedError(this, errorString(result.first, static_cast<int>(result.first)), result.second);
        return Failed;
    case Okular::GenericSigningError:
        KMessageBox::detailedError(this, errorString(result.first, newFilePath), result.second);
        return Failed;
    case Okular::UserCancelled:
        return Cancelled;
    case Okular::BadPassphrase:
        KMessageBox::detailedError(this, errorString(result.first, {}), result.second);
        return Cancelled;
    case Okular::SignatureWriteFailed:
        KMessageBox::detailedError(this, errorString(result.first, newFilePath), result.second);
        return Failed;
    }
    // We should not end here
    Q_ASSERT(false);
    return Failed;
}
#endif

void PageView::slotProcessMovieAction(const Okular::MovieAction *action)
{
    const Okular::MovieAnnotation *movieAnnotation = action->annotation();
    if (!movieAnnotation) {
        return;
    }

    const Okular::Movie *movie = movieAnnotation->movie();
    if (!movie) {
        return;
    }

    const int currentPage = d->document->viewport().pageNumber;

    PageViewItem *item = d->items.at(currentPage);
    if (!item) {
        return;
    }

    VideoWidget *vw = item->videoWidgets().value(movie);
    if (!vw) {
        return;
    }

    vw->show();

    switch (action->operation()) {
    case Okular::MovieAction::Play:
        vw->stop();
        vw->play();
        break;
    case Okular::MovieAction::Stop:
        vw->stop();
        break;
    case Okular::MovieAction::Pause:
        vw->pause();
        break;
    case Okular::MovieAction::Resume:
        vw->play();
        break;
    };
}

void PageView::slotProcessRenditionAction(const Okular::RenditionAction *action)
{
    const Okular::Movie *movie = action->movie();
    if (!movie) {
        return;
    }

    const int currentPage = d->document->viewport().pageNumber;

    PageViewItem *item = d->items.at(currentPage);
    if (!item) {
        return;
    }

    VideoWidget *vw = item->videoWidgets().value(movie);
    if (!vw) {
        return;
    }

    if (action->operation() == Okular::RenditionAction::None) {
        return;
    }

    vw->show();

    switch (action->operation()) {
    case Okular::RenditionAction::Play:
        vw->stop();
        vw->play();
        break;
    case Okular::RenditionAction::Stop:
        vw->stop();
        break;
    case Okular::RenditionAction::Pause:
        vw->pause();
        break;
    case Okular::RenditionAction::Resume:
        vw->play();
        break;
    default:
        return;
    };
}

void PageView::slotFitWindowToPage()
{
    const PageViewItem *currentPageItem = nullptr;
    QSize viewportSize = viewport()->size();
    for (const PageViewItem *pageItem : std::as_const(d->items)) {
        if (pageItem->isVisible()) {
            currentPageItem = pageItem;
            break;
        }
    }

    if (!currentPageItem) {
        return;
    }

    const QSize pageSize = QSize(currentPageItem->uncroppedWidth() + kcolWidthMargin, currentPageItem->uncroppedHeight() + krowHeightMargin);
    if (verticalScrollBar()->isVisible()) {
        viewportSize.setWidth(viewportSize.width() + verticalScrollBar()->width());
    }
    if (horizontalScrollBar()->isVisible()) {
        viewportSize.setHeight(viewportSize.height() + horizontalScrollBar()->height());
    }
    Q_EMIT fitWindowToPage(viewportSize, pageSize);
}

void PageView::slotSelectPage()
{
    textSelectionClear();
    const int currentPage = d->document->viewport().pageNumber;
    const PageViewItem *item = d->items.at(currentPage);

    if (item) {
        std::unique_ptr<Okular::RegularAreaRect> area = textSelectionForItem(item);
        d->pagesWithTextSelection.insert(currentPage);
        d->document->setPageTextSelection(currentPage, std::move(area), palette().color(QPalette::Active, QPalette::Highlight));
    }
}

void PageView::highlightSignatureFormWidget(const Okular::FormFieldSignature *form)
{
    QList<PageViewItem *>::const_iterator dIt = d->items.constBegin(), dEnd = d->items.constEnd();
    for (; dIt != dEnd; ++dIt) {
        const QSet<FormWidgetIface *> fwi = (*dIt)->formWidgets();
        for (FormWidgetIface *fw : fwi) {
            if (fw->formField() == form) {
                SignatureEdit *widget = static_cast<SignatureEdit *>(fw);
                widget->setDummyMode(true);
                QTimer::singleShot(250, this, [=] { widget->setDummyMode(false); });
                return;
            }
        }
    }
}

// END private SLOTS

/* kate: replace-tabs on; indent-width 4; */
