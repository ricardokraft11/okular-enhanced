/*
    SPDX-FileCopyrightText: 2004-2006 Albert Astals Cid <aacid@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "toc.h"

// qt/kde includes
#include <QApplication>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLayout>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMimeDatabase>
#include <QMimeType>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QTreeView>
#include <qdom.h>

#include <KLineEdit>
#include <KLocalizedString>
#include <KTitleWidget>

#include <kwidgetsaddons_version.h>

// local includes
#include "core/action.h"
#include "gui/tocmodel.h"
#include "ktreeviewsearchline.h"
#include "pageitemdelegate.h"
#include "settings.h"

namespace
{
enum class NativeBookmarkDropZone { None, Before, Into, After };

NativeBookmarkDropZone nativeBookmarkDropZoneForPosition(const QRect &targetRect, int y)
{
    if (targetRect.isEmpty()) {
        return NativeBookmarkDropZone::None;
    }

    const int relativeY = y - targetRect.top();
    const int edgeZoneHeight = qMax(1, (targetRect.height() * 2) / 5);

    if (relativeY < edgeZoneHeight) {
        return NativeBookmarkDropZone::Before;
    }
    if (relativeY >= targetRect.height() - edgeZoneHeight) {
        return NativeBookmarkDropZone::After;
    }
    return NativeBookmarkDropZone::Into;
}

class NativeBookmarkTreeView final : public QTreeView
{
public:
    explicit NativeBookmarkTreeView(QWidget *parent = nullptr)
        : QTreeView(parent)
    {
    }

    QItemSelectionModel::SelectionFlags selectionCommand(const QModelIndex &index, const QEvent *event) const override
    {
        if (event && index.isValid() && selectionModel()
            && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)) {
            const auto *mouseEvent = static_cast<const QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton && mouseEvent->modifiers() == Qt::NoModifier
                && selectionModel()->isSelected(index) && selectionModel()->selectedRows().size() > 1) {
                return QItemSelectionModel::NoUpdate;
            }
        }
        return QTreeView::selectionCommand(index, event);
    }

    void setNativeBookmarkDropPreview(const QModelIndex &index, NativeBookmarkDropZone zone)
    {
        if (m_previewIndex == index && m_previewZone == zone) {
            return;
        }

        const QRect oldRect = previewUpdateRect();
        m_previewIndex = index;
        m_previewZone = index.isValid() ? zone : NativeBookmarkDropZone::None;
        const QRect newRect = previewUpdateRect();

        if (oldRect.isValid()) {
            viewport()->update(oldRect);
        }
        if (newRect.isValid()) {
            viewport()->update(newRect);
        }
    }

    void clearNativeBookmarkDropPreview()
    {
        setNativeBookmarkDropPreview(QModelIndex(), NativeBookmarkDropZone::None);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QTreeView::paintEvent(event);

        if (!m_previewIndex.isValid() || m_previewZone == NativeBookmarkDropZone::None) {
            return;
        }

        const QRect rowRect = visualRect(m_previewIndex);
        if (!rowRect.isValid()) {
            return;
        }

        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor accent = palette().highlight().color();

        if (m_previewZone == NativeBookmarkDropZone::Into) {
            QRect highlightRect = rowRect.adjusted(2, 2, -2, -2);
            highlightRect.setRight(viewport()->width() - 4);
            QColor fill = accent;
            fill.setAlpha(45);
            QPen pen(accent, 2);
            painter.setPen(pen);
            painter.setBrush(fill);
            painter.drawRoundedRect(highlightRect, 5, 5);
            return;
        }

        const int y = m_previewZone == NativeBookmarkDropZone::Before ? rowRect.top() + 1 : rowRect.bottom() - 1;
        const int left = qMax(2, rowRect.left() + 4);
        const int right = viewport()->width() - 5;
        QPen pen(accent, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.drawLine(QPoint(left, y), QPoint(right, y));
        painter.setBrush(accent);
        painter.drawPolygon(QPolygon() << QPoint(left, y) << QPoint(left + 7, y - 4) << QPoint(left + 7, y + 4));
    }

private:
    QRect previewUpdateRect() const
    {
        if (!m_previewIndex.isValid() || m_previewZone == NativeBookmarkDropZone::None) {
            return QRect();
        }
        QRect rect = visualRect(m_previewIndex);
        if (!rect.isValid()) {
            return QRect();
        }
        rect.setLeft(0);
        rect.setRight(viewport()->width());
        return rect.adjusted(0, -6, 0, 6);
    }

    QModelIndex m_previewIndex;
    NativeBookmarkDropZone m_previewZone = NativeBookmarkDropZone::None;
};

struct NativeBookmarkDropTarget {
    QModelIndex index;
    NativeBookmarkDropZone zone = NativeBookmarkDropZone::None;
};

NativeBookmarkDropTarget nativeBookmarkDropTargetAt(QTreeView *treeView, const QPoint &position)
{
    QModelIndex targetIndex = treeView->indexAt(position);
    if (targetIndex.isValid()) {
        return {targetIndex, nativeBookmarkDropZoneForPosition(treeView->visualRect(targetIndex), position.y())};
    }

    QModelIndex firstVisibleIndex = treeView->indexAt(QPoint(0, 0));
    if (!firstVisibleIndex.isValid() && treeView->model() && treeView->model()->rowCount() > 0) {
        firstVisibleIndex = treeView->model()->index(0, 0);
    }
    if (firstVisibleIndex.isValid()) {
        const QRect firstRect = treeView->visualRect(firstVisibleIndex);
        if (position.y() < firstRect.top()) {
            return {firstVisibleIndex, NativeBookmarkDropZone::Before};
        }
    }

    QModelIndex lastVisibleIndex = firstVisibleIndex;
    for (QModelIndex next = treeView->indexBelow(lastVisibleIndex); next.isValid(); next = treeView->indexBelow(lastVisibleIndex)) {
        lastVisibleIndex = next;
    }
    if (lastVisibleIndex.isValid()) {
        const QRect lastRect = treeView->visualRect(lastVisibleIndex);
        if (position.y() > lastRect.bottom()) {
            return {lastVisibleIndex, NativeBookmarkDropZone::After};
        }
    }

    return {};
}

bool isLocalPdfUrl(const QUrl &url, QString *localPath = nullptr)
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
}

TOC::TOC(QWidget *parent, Okular::Document *document)
    : QWidget(parent)
    , m_document(document)
{
    QVBoxLayout *mainlay = new QVBoxLayout(this);
    mainlay->setSpacing(6);

    KTitleWidget *titleWidget = new KTitleWidget(this);
    titleWidget->setLevel(4);
    titleWidget->setText(i18n("Contents"));
    mainlay->addWidget(titleWidget);
    mainlay->setAlignment(titleWidget, Qt::AlignHCenter);
    m_searchLine = new KTreeViewSearchLine(this);
    mainlay->addWidget(m_searchLine);
    m_searchLine->setPlaceholderText(i18n("Search…"));
    m_searchLine->setCaseSensitivity(Okular::Settings::self()->contentsSearchCaseSensitive() ? Qt::CaseSensitive : Qt::CaseInsensitive);
    m_searchLine->setRegularExpression(Okular::Settings::self()->contentsSearchRegularExpression());
    connect(m_searchLine, &KTreeViewSearchLine::searchOptionsChanged, this, &TOC::saveSearchOptions);

    m_treeView = new NativeBookmarkTreeView(this);
    mainlay->addWidget(m_treeView);
    m_model = new TOCModel(document, m_treeView);
    m_treeView->setModel(m_model);
    m_treeView->setSortingEnabled(false);
    m_treeView->setRootIsDecorated(true);
    m_treeView->setAlternatingRowColors(true);
    m_treeView->setItemDelegate(new PageItemDelegate(m_treeView));
    m_treeView->header()->hide();
    m_treeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_treeView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_treeView->setDragEnabled(true);
    m_treeView->viewport()->setAcceptDrops(true);
    m_treeView->setDropIndicatorShown(true);
    m_treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_treeView->viewport()->installEventFilter(this);
    m_treeView->installEventFilter(this);
    connect(m_treeView, &QTreeView::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (m_skipNextCustomContextMenu) {
            m_skipNextCustomContextMenu = false;
            return;
        }
        showNativeBookmarkContextMenu(pos, m_treeView->viewport()->mapToGlobal(pos));
    });
    connect(m_treeView, &QTreeView::clicked, this, &TOC::slotExecuted);
    connect(m_treeView, &QTreeView::activated, this, &TOC::slotExecuted);
    m_searchLine->setTreeView(m_treeView);
}

TOC::~TOC()
{
    m_document->removeObserver(this);
}

void TOC::notifySetup(const QList<Okular::Page *> & /*pages*/, int setupFlags)
{
    if (!(setupFlags & Okular::DocumentObserver::DocumentChanged)) {
        return;
    }

    // clear contents
    m_model->clear();

    // request synopsis description (is a dom tree)
    const Okular::DocumentSynopsis *syn = m_document->documentSynopsis();
    if (!syn) {
        if (m_document->isOpened()) {
            // Make sure we clear the reload old model data
            m_model->setOldModelData(nullptr, QList<QModelIndex>());
        }
        Q_EMIT hasTOC(false);
        return;
    }

    m_model->fill(syn);
    Q_EMIT hasTOC(!m_model->isEmpty());
}

void TOC::notifyCurrentPageChanged(int, int)
{
    m_model->setCurrentViewport(m_document->viewport());
}

void TOC::prepareForReload()
{
    if (m_model->isEmpty()) {
        return;
    }

    const QList<QModelIndex> list = expandedNodes();
    TOCModel *m = m_model;
    m_model = new TOCModel(m_document, m_treeView);
    m_model->setOldModelData(m, list);
    m->setParent(nullptr);
}

void TOC::rollbackReload()
{
    if (!m_model->hasOldModelData()) {
        return;
    }

    TOCModel *m = m_model;
    m_model = m->clearOldModelData();
    m_model->setParent(m_treeView);
    delete m;
}

void TOC::finishReload()
{
    m_treeView->setModel(m_model);
    m_model->setParent(m_treeView);
}

QList<QModelIndex> TOC::expandedNodes(const QModelIndex &parent) const
{
    QList<QModelIndex> list;
    for (int i = 0; i < m_model->rowCount(parent); i++) {
        const QModelIndex index = m_model->index(i, 0, parent);
        if (m_treeView->isExpanded(index)) {
            list << index;
        }
        if (m_model->hasChildren(index)) {
            list << expandedNodes(index);
        }
    }
    return list;
}

void TOC::reparseConfig()
{
    m_searchLine->setCaseSensitivity(Okular::Settings::contentsSearchCaseSensitive() ? Qt::CaseSensitive : Qt::CaseInsensitive);
    m_searchLine->setRegularExpression(Okular::Settings::contentsSearchRegularExpression());
    m_treeView->update();
}

void TOC::slotExecuted(const QModelIndex &index)
{
    if (!index.isValid()) {
        return;
    }

    QString url = m_model->urlForIndex(index);
    if (!url.isEmpty()) {
        Okular::BrowseAction action(QUrl::fromLocalFile(url));
        m_document->processAction(&action);
        return;
    }

    QString externalFileName = m_model->externalFileNameForIndex(index);
    Okular::DocumentViewport viewport = m_model->viewportForIndex(index);
    if (!externalFileName.isEmpty()) {
        Okular::GotoAction action(externalFileName, viewport);
        m_document->processAction(&action);
    } else if (viewport.isValid()) {
        m_document->setViewport(viewport);
    }
}

void TOC::saveSearchOptions()
{
    Okular::Settings::setContentsSearchRegularExpression(m_searchLine->regularExpression());
    Okular::Settings::setContentsSearchCaseSensitive(m_searchLine->caseSensitivity() == Qt::CaseSensitive ? true : false);
    Okular::Settings::self()->save();
}

QString TOC::nativeBookmarkPathForIndex(const QModelIndex &index) const
{
    if (!index.isValid()) {
        return QString();
    }

    QStringList parts;
    QModelIndex current = index;
    while (current.isValid()) {
        parts.prepend(QString::number(current.row()));
        current = current.parent();
    }
    return parts.join(QLatin1Char('/'));
}

QStringList TOC::selectedNativeBookmarkPaths() const
{
    QStringList paths;
    const QModelIndexList selected = m_treeView->selectionModel() ? m_treeView->selectionModel()->selectedRows() : QModelIndexList();
    for (const QModelIndex &index : selected) {
        const QString path = nativeBookmarkPathForIndex(index);
        if (!path.isEmpty() && !paths.contains(path)) {
            paths.append(path);
        }
    }
    return paths;
}

QString TOC::nativeBookmarkHelper() const
{
    QString helper = QStandardPaths::findExecutable(QStringLiteral("okular-native-bookmark"));
    if (!helper.isEmpty()) {
        return helper;
    }

    const QString localHelper = QStandardPaths::writableLocation(QStandardPaths::HomeLocation) + QStringLiteral("/.local/bin/okular-native-bookmark");
    if (QFileInfo(localHelper).isExecutable()) {
        return localHelper;
    }
    return QString();
}

QString TOC::writableLocalPdfPath() const
{
    if (!m_document || !m_document->isOpened()) {
        QMessageBox::warning(const_cast<TOC *>(this), i18n("Bookmarks nativos"), i18n("Abra um PDF local antes de editar bookmarks nativos."));
        return QString();
    }

    const QUrl documentUrl = m_document->currentDocument();
    QString pdfPath;
    if (!isLocalPdfUrl(documentUrl, &pdfPath)) {
        QMessageBox::warning(const_cast<TOC *>(this), i18n("Bookmarks nativos"), i18n("Bookmarks nativos só podem ser editados em PDFs locais nesta versão."));
        return QString();
    }

    const QFileInfo pdfInfo(pdfPath);
    if (!pdfInfo.isFile() || !pdfInfo.isWritable()) {
        QMessageBox::warning(const_cast<TOC *>(this), i18n("Bookmarks nativos"), i18n("O arquivo PDF atual não pode ser escrito:\n%1", pdfPath));
        return QString();
    }
    return pdfPath;
}

bool TOC::runNativeBookmarkCommand(const QStringList &arguments)
{
    const QString helper = nativeBookmarkHelper();
    if (helper.isEmpty()) {
        QMessageBox::critical(this, i18n("Bookmarks nativos"), i18n("Helper okular-native-bookmark não encontrado."));
        return false;
    }

    QProcess process;
    process.setProgram(helper);
    process.setArguments(arguments);
    process.start();
    if (!process.waitForFinished(120000)) {
        process.kill();
        process.waitForFinished();
        QMessageBox::critical(this, i18n("Bookmarks nativos"), i18n("A edição do bookmark nativo demorou demais e foi interrompida."));
        return false;
    }

    const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QMessageBox::critical(this, i18n("Bookmarks nativos"), stderrText.isEmpty() ? i18n("Não foi possível editar o bookmark nativo.") : stderrText);
        return false;
    }

    return true;
}

QString TOC::ensureNativeBookmarkBackup(const QString &pdfPath)
{
    if (pdfPath.isEmpty()) {
        return QString();
    }

    const auto existing = m_nativeBookmarkOriginalBackups.constFind(pdfPath);
    if (existing != m_nativeBookmarkOriginalBackups.constEnd() && QFileInfo::exists(existing.value())) {
        return existing.value();
    }

    const QFileInfo pdfInfo(pdfPath);
    const QString backupDirPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/native-bookmark-backups");
    QDir backupDir;
    if (!backupDir.mkpath(backupDirPath)) {
        QMessageBox::critical(this, i18n("Bookmarks nativos"), i18n("Não foi possível criar o diretório de backup temporário para bookmarks nativos:\n%1", backupDirPath));
        return QString();
    }

    const QString backupPath = backupDirPath + QLatin1Char('/') + QStringLiteral("%1-%2-%3.original.pdf")
                                                       .arg(QString::number(QCoreApplication::applicationPid()), QString::number(QDateTime::currentMSecsSinceEpoch()), pdfInfo.fileName());
    if (!QFile::copy(pdfPath, backupPath)) {
        QMessageBox::critical(this, i18n("Bookmarks nativos"), i18n("Não foi possível preservar uma cópia temporária do PDF antes de editar bookmarks nativos:\n%1", backupPath));
        return QString();
    }

    m_nativeBookmarkOriginalBackups.insert(pdfPath, backupPath);
    return backupPath;
}

bool TOC::runNativeBookmarkMutation(const QString &pdfPath, const QStringList &arguments)
{
    const auto existing = m_nativeBookmarkOriginalBackups.constFind(pdfPath);
    const bool hadBackup = existing != m_nativeBookmarkOriginalBackups.constEnd() && QFileInfo::exists(existing.value());
    const QString backupPath = ensureNativeBookmarkBackup(pdfPath);
    if (backupPath.isEmpty()) {
        return false;
    }

    if (!runNativeBookmarkCommand(arguments)) {
        if (!hadBackup) {
            QFile::remove(backupPath);
            m_nativeBookmarkOriginalBackups.remove(pdfPath);
        }
        return false;
    }

    Q_EMIT nativeBookmarkPdfMutated(pdfPath, backupPath);
    return true;
}

void TOC::setCurrentIndexForNativeBookmarkContextMenu(const QModelIndex &index)
{
    QItemSelectionModel *selectionModel = m_treeView->selectionModel();
    if (selectionModel && selectionModel->isSelected(index) && selectionModel->selectedRows().size() > 1) {
        selectionModel->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
        return;
    }

    m_treeView->setCurrentIndex(index);
}

void TOC::showNativeBookmarkContextMenu(const QPoint &treeViewPos, const QPoint &globalPos)
{
    const QModelIndex index = m_treeView->indexAt(treeViewPos);
    if (!index.isValid()) {
        return;
    }

    setCurrentIndexForNativeBookmarkContextMenu(index);

    QStringList selectedPaths = selectedNativeBookmarkPaths();
    const QString clickedPath = nativeBookmarkPathForIndex(index);
    if (selectedPaths.isEmpty() && !clickedPath.isEmpty()) {
        selectedPaths.append(clickedPath);
    }
    const int selectionCount = selectedPaths.size();

    QMenu menu(this);
    QAction *goToAction = menu.addAction(i18n("Ir para este bookmark"));
    goToAction->setEnabled(selectionCount <= 1);
    menu.addSeparator();
    QAction *renameAction = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-rename")), i18n("Renomear bookmark nativo..."));
    renameAction->setEnabled(selectionCount <= 1);
    QAction *removeAction = nullptr;
    if (selectionCount > 1) {
        removeAction = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), i18np("Remover %1 bookmark nativo", "Remover %1 bookmarks nativos", selectionCount));
    } else {
        removeAction = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), i18n("Remover bookmark nativo"));
    }
    menu.addSeparator();
    QAction *defaultMenuAction = menu.addAction(i18n("Abrir menu padrão do Okular..."));
    defaultMenuAction->setEnabled(selectionCount <= 1);

    QAction *chosen = menu.exec(globalPos);
    if (!chosen) {
        return;
    }
    if (chosen == goToAction) {
        slotExecuted(index);
    } else if (chosen == renameAction) {
        renameNativeBookmark(index);
    } else if (chosen == removeAction) {
        if (selectionCount > 1) {
            removeNativeBookmarks(selectedPaths);
        } else {
            removeNativeBookmark(index);
        }
    } else if (chosen == defaultMenuAction) {
        Q_EMIT rightClick(m_model->viewportForIndex(index), globalPos, m_model->data(index).toString());
    }
}

void TOC::renameNativeBookmark(const QModelIndex &index)
{
    const QString pdfPath = writableLocalPdfPath();
    const QString path = nativeBookmarkPathForIndex(index);
    if (pdfPath.isEmpty() || path.isEmpty()) {
        return;
    }

    bool ok = false;
    const QString oldTitle = m_model->data(index).toString();
    const QString newTitle = QInputDialog::getText(this, i18n("Renomear bookmark nativo"), i18n("Novo nome do bookmark:"), QLineEdit::Normal, oldTitle, &ok).trimmed();
    if (!ok || newTitle.isEmpty() || newTitle == oldTitle) {
        return;
    }

    runNativeBookmarkMutation(pdfPath,
                              QStringList() << QStringLiteral("rename") << pdfPath << QStringLiteral("--path") << path << QStringLiteral("--title") << newTitle);
}

void TOC::removeNativeBookmark(const QModelIndex &index)
{
    const QString pdfPath = writableLocalPdfPath();
    const QString path = nativeBookmarkPathForIndex(index);
    if (pdfPath.isEmpty() || path.isEmpty()) {
        return;
    }

    const QString title = m_model->data(index).toString();
    if (QMessageBox::question(this, i18n("Remover bookmark nativo"), i18n("Remover o bookmark nativo '%1' e seus sub-bookmarks?", title), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
        return;
    }

    runNativeBookmarkMutation(pdfPath, QStringList() << QStringLiteral("remove") << pdfPath << QStringLiteral("--path") << path);
}

void TOC::moveNativeBookmarkInto(const QString &sourcePath, const QString &targetPath)
{
    const QString pdfPath = writableLocalPdfPath();
    if (pdfPath.isEmpty() || sourcePath.isEmpty() || targetPath.isEmpty()) {
        return;
    }

    runNativeBookmarkMutation(pdfPath, QStringList() << QStringLiteral("move-into") << pdfPath << QStringLiteral("--source") << sourcePath << QStringLiteral("--target") << targetPath);
}

void TOC::moveNativeBookmarkRelative(const QString &sourcePath, const QString &targetPath, const QString &command)
{
    const QString pdfPath = writableLocalPdfPath();
    if (pdfPath.isEmpty() || sourcePath.isEmpty() || targetPath.isEmpty() || command.isEmpty()) {
        return;
    }

    runNativeBookmarkMutation(pdfPath, QStringList() << command << pdfPath << QStringLiteral("--source") << sourcePath << QStringLiteral("--target") << targetPath);
}

void TOC::removeNativeBookmarks(const QStringList &paths)
{
    if (paths.isEmpty()) {
        return;
    }
    if (paths.size() == 1) {
        const QModelIndex index = m_treeView->currentIndex();
        if (index.isValid()) {
            removeNativeBookmark(index);
            return;
        }
    }

    const QString pdfPath = writableLocalPdfPath();
    if (pdfPath.isEmpty()) {
        return;
    }

    if (QMessageBox::question(this,
                              i18n("Remover bookmarks nativos"),
                              i18np("Remover o bookmark nativo selecionado e seus sub-bookmarks?",
                                    "Remover %1 bookmarks nativos selecionados e seus sub-bookmarks?",
                                    paths.size()),
                              QMessageBox::Yes | QMessageBox::Cancel,
                              QMessageBox::Cancel)
        != QMessageBox::Yes) {
        return;
    }

    runNativeBookmarkMutation(pdfPath,
                              QStringList() << QStringLiteral("remove-many") << pdfPath << QStringLiteral("--paths") << paths.join(QLatin1Char(',')));
}

void TOC::moveNativeBookmarksInto(const QStringList &sourcePaths, const QString &targetPath)
{
    const QString pdfPath = writableLocalPdfPath();
    if (pdfPath.isEmpty() || sourcePaths.isEmpty() || targetPath.isEmpty()) {
        return;
    }

    runNativeBookmarkMutation(pdfPath,
                              QStringList() << QStringLiteral("move-into-many") << pdfPath << QStringLiteral("--sources") << sourcePaths.join(QLatin1Char(',')) << QStringLiteral("--target") << targetPath);
}

void TOC::moveNativeBookmarksRelative(const QStringList &sourcePaths, const QString &targetPath, const QString &command)
{
    const QString pdfPath = writableLocalPdfPath();
    if (pdfPath.isEmpty() || sourcePaths.isEmpty() || targetPath.isEmpty() || command.isEmpty()) {
        return;
    }

    runNativeBookmarkMutation(pdfPath,
                              QStringList() << command << pdfPath << QStringLiteral("--sources") << sourcePaths.join(QLatin1Char(',')) << QStringLiteral("--target") << targetPath);
}

bool TOC::eventFilter(QObject *object, QEvent *event)
{
    const bool isViewportEvent = object == m_treeView->viewport();
    const bool isTreeViewEvent = object == m_treeView;
    if (!isViewportEvent && !isTreeViewEvent) {
        return QWidget::eventFilter(object, event);
    }

    auto decodeMimePaths = [](const QMimeData *mime) {
        QStringList paths;
        if (mime->hasFormat(QStringLiteral("application/x-okular-native-bookmark-paths"))) {
            const QString encoded = QString::fromUtf8(mime->data(QStringLiteral("application/x-okular-native-bookmark-paths")));
            for (const QString &piece : encoded.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                paths.append(piece);
            }
        } else if (mime->hasFormat(QStringLiteral("application/x-okular-native-bookmark-path"))) {
            const QString encoded = QString::fromUtf8(mime->data(QStringLiteral("application/x-okular-native-bookmark-path")));
            if (!encoded.isEmpty()) {
                paths.append(encoded);
            }
        }
        return paths;
    };

    auto dropIsValid = [](const QStringList &sources, const QString &targetPath, NativeBookmarkDropZone zone) {
        if (sources.isEmpty() || targetPath.isEmpty() || zone == NativeBookmarkDropZone::None) {
            return false;
        }
        for (const QString &source : sources) {
            if (source.isEmpty()) {
                return false;
            }
            if (source == targetPath) {
                return false;
            }
            if (targetPath.startsWith(source + QLatin1Char('/'))) {
                return false;
            }
        }
        return true;
    };

    if (isTreeViewEvent) {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Delete && keyEvent->modifiers() == Qt::NoModifier) {
                const QStringList selectedPaths = selectedNativeBookmarkPaths();
                if (!selectedPaths.isEmpty()) {
                    if (selectedPaths.size() == 1) {
                        const QModelIndex current = m_treeView->currentIndex();
                        if (current.isValid()) {
                            removeNativeBookmark(current);
                        }
                    } else {
                        removeNativeBookmarks(selectedPaths);
                    }
                    return true;
                }
            }
        }
        return QWidget::eventFilter(object, event);
    }

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::RightButton) {
            const QModelIndex index = m_treeView->indexAt(mouseEvent->pos());
            if (index.isValid() && m_treeView->selectionModel() && m_treeView->selectionModel()->isSelected(index)
                && selectedNativeBookmarkPaths().size() > 1) {
                m_skipNextCustomContextMenu = true;
                const QPoint global = m_treeView->viewport()->mapToGlobal(mouseEvent->pos());
                showNativeBookmarkContextMenu(mouseEvent->pos(), global);
                return true;
            }
            break;
        }
        if (mouseEvent->button() == Qt::LeftButton) {
            const QModelIndex index = m_treeView->indexAt(mouseEvent->pos());
            m_dragStartPosition = mouseEvent->pos();
            m_dragSourcePaths.clear();
            m_multiSelectionPressIndex = QPersistentModelIndex();
            const QString clickedPath = nativeBookmarkPathForIndex(index);
            if (!clickedPath.isEmpty()) {
                const QStringList selectedPaths = selectedNativeBookmarkPaths();
                if (selectedPaths.size() > 1 && selectedPaths.contains(clickedPath)) {
                    m_dragSourcePaths = selectedPaths;
                    if (mouseEvent->modifiers() == Qt::NoModifier) {
                        m_multiSelectionPressIndex = QPersistentModelIndex(index);
                    }
                } else {
                    m_dragSourcePaths.append(clickedPath);
                }
            }
        }
        break;
    }
    case QEvent::MouseMove: {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (!(mouseEvent->buttons() & Qt::LeftButton) || m_dragSourcePaths.isEmpty()) {
            break;
        }
        if ((mouseEvent->pos() - m_dragStartPosition).manhattanLength() < QApplication::startDragDistance()) {
            break;
        }
        m_multiSelectionPressIndex = QPersistentModelIndex();
        auto *drag = new QDrag(m_treeView);
        auto *mimeData = new QMimeData;
        mimeData->setData(QStringLiteral("application/x-okular-native-bookmark-paths"), m_dragSourcePaths.join(QLatin1Char(',')).toUtf8());
        if (m_dragSourcePaths.size() == 1) {
            mimeData->setData(QStringLiteral("application/x-okular-native-bookmark-path"), m_dragSourcePaths.first().toUtf8());
        }
        drag->setMimeData(mimeData);
        drag->exec(Qt::MoveAction);
        static_cast<NativeBookmarkTreeView *>(m_treeView)->clearNativeBookmarkDropPreview();
        m_dragSourcePaths.clear();
        return true;
    }
    case QEvent::MouseButtonRelease: {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton && m_multiSelectionPressIndex.isValid()) {
            QItemSelectionModel *selectionModel = m_treeView->selectionModel();
            const QModelIndex collapseTarget = m_multiSelectionPressIndex;
            m_multiSelectionPressIndex = QPersistentModelIndex();
            if (selectionModel && collapseTarget.isValid()) {
                selectionModel->select(collapseTarget, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                m_treeView->setCurrentIndex(collapseTarget);
            }
        }
        break;
    }
    case QEvent::DragEnter:
    case QEvent::DragMove: {
        auto *dragEvent = static_cast<QDragMoveEvent *>(event);
        const QStringList sources = decodeMimePaths(dragEvent->mimeData());
        if (sources.isEmpty()) {
            break;
        }

        const NativeBookmarkDropTarget target = nativeBookmarkDropTargetAt(m_treeView, dragEvent->position().toPoint());
        const QString targetPath = nativeBookmarkPathForIndex(target.index);
        if (dropIsValid(sources, targetPath, target.zone)) {
            static_cast<NativeBookmarkTreeView *>(m_treeView)->setNativeBookmarkDropPreview(target.index, target.zone);
            dragEvent->setDropAction(Qt::MoveAction);
            dragEvent->accept();
            return true;
        }

        static_cast<NativeBookmarkTreeView *>(m_treeView)->clearNativeBookmarkDropPreview();
        dragEvent->ignore();
        return true;
    }
    case QEvent::DragLeave: {
        static_cast<NativeBookmarkTreeView *>(m_treeView)->clearNativeBookmarkDropPreview();
        break;
    }
    case QEvent::Drop: {
        auto *dropEvent = static_cast<QDropEvent *>(event);
        const QPoint dropPosition = dropEvent->position().toPoint();
        const NativeBookmarkDropTarget target = nativeBookmarkDropTargetAt(m_treeView, dropPosition);
        const QStringList sources = decodeMimePaths(dropEvent->mimeData());
        const QString targetPath = nativeBookmarkPathForIndex(target.index);
        static_cast<NativeBookmarkTreeView *>(m_treeView)->clearNativeBookmarkDropPreview();
        if (dropIsValid(sources, targetPath, target.zone)) {
            if (sources.size() == 1) {
                const QString sourcePath = sources.first();
                if (target.zone == NativeBookmarkDropZone::Before) {
                    moveNativeBookmarkRelative(sourcePath, targetPath, QStringLiteral("move-before"));
                } else if (target.zone == NativeBookmarkDropZone::After) {
                    moveNativeBookmarkRelative(sourcePath, targetPath, QStringLiteral("move-after"));
                } else {
                    moveNativeBookmarkInto(sourcePath, targetPath);
                }
            } else {
                if (target.zone == NativeBookmarkDropZone::Before) {
                    moveNativeBookmarksRelative(sources, targetPath, QStringLiteral("move-before-many"));
                } else if (target.zone == NativeBookmarkDropZone::After) {
                    moveNativeBookmarksRelative(sources, targetPath, QStringLiteral("move-after-many"));
                } else {
                    moveNativeBookmarksInto(sources, targetPath);
                }
            }
            dropEvent->setDropAction(Qt::MoveAction);
            dropEvent->accept();
            return true;
        }
        break;
    }
    default:
        break;
    }

    return QWidget::eventFilter(object, event);
}

void TOC::contextMenuEvent(QContextMenuEvent *e)
{
    QModelIndex index = m_treeView->currentIndex();
    if (!index.isValid()) {
        return;
    }

    Okular::DocumentViewport viewport = m_model->viewportForIndex(index);

    Q_EMIT rightClick(viewport, e->globalPos(), m_model->data(index).toString());
}

void TOC::expandRecursively()
{
    QList<QModelIndex> worklist = {m_treeView->currentIndex()};
    if (!worklist[0].isValid()) {
        return;
    }
    while (!worklist.isEmpty()) {
        QModelIndex index = worklist.takeLast();
        m_treeView->expand(index);
        for (int i = 0; i < m_model->rowCount(index); i++) {
            worklist += m_model->index(i, 0, index);
        }
    }
}

void TOC::collapseRecursively()
{
    QList<QModelIndex> worklist = {m_treeView->currentIndex()};
    if (!worklist[0].isValid()) {
        return;
    }
    while (!worklist.isEmpty()) {
        QModelIndex index = worklist.takeLast();
        m_treeView->collapse(index);
        for (int i = 0; i < m_model->rowCount(index); i++) {
            worklist += m_model->index(i, 0, index);
        }
    }
}

void TOC::expandAll()
{
    m_treeView->expandAll();
}

void TOC::collapseAll()
{
    m_treeView->collapseAll();
}
