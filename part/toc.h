/*
    SPDX-FileCopyrightText: 2004-2006 Albert Astals Cid <aacid@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef _OKULAR_TOC_H_
#define _OKULAR_TOC_H_

#include "core/document.h"
#include "core/observer.h"
#include <QHash>
#include <QModelIndex>
#include <QPersistentModelIndex>
#include <QPoint>
#include <qwidget.h>

#include "okularpart_export.h"

class QModelIndex;
class QTreeView;
class KTreeViewSearchLine;
class TOCModel;

namespace Okular
{
class Document;
class PartTest;
}

class OKULARPART_EXPORT TOC : public QWidget, public Okular::DocumentObserver
{
    Q_OBJECT
    friend class Okular::PartTest;

public:
    TOC(QWidget *parent, Okular::Document *document);
    ~TOC() override;

    // inherited from DocumentObserver
    void notifySetup(const QList<Okular::Page *> &pages, int setupFlags) override;
    void notifyCurrentPageChanged(int previous, int current) override;

    void reparseConfig();

    void prepareForReload();
    void rollbackReload();
    void finishReload();

public Q_SLOTS:
    void expandRecursively();
    void collapseRecursively();
    void expandAll();
    void collapseAll();

Q_SIGNALS:
    void hasTOC(bool has);
    void rightClick(const Okular::DocumentViewport &, const QPoint, const QString &);
    void nativeBookmarkPdfMutated(const QString &pdfPath, const QString &originalBackupPath);

private Q_SLOTS:
    void slotExecuted(const QModelIndex &);
    void saveSearchOptions();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    QList<QModelIndex> expandedNodes(const QModelIndex &parent = QModelIndex()) const;
    QString nativeBookmarkPathForIndex(const QModelIndex &index) const;
    QStringList selectedNativeBookmarkPaths() const;
    QString nativeBookmarkHelper() const;
    QString writableLocalPdfPath() const;
    bool runNativeBookmarkCommand(const QStringList &arguments);
    QString ensureNativeBookmarkBackup(const QString &pdfPath);
    bool runNativeBookmarkMutation(const QString &pdfPath, const QStringList &arguments);
    void setCurrentIndexForNativeBookmarkContextMenu(const QModelIndex &index);
    void showNativeBookmarkContextMenu(const QPoint &treeViewPos, const QPoint &globalPos);
    void renameNativeBookmark(const QModelIndex &index);
    void removeNativeBookmark(const QModelIndex &index);
    void removeNativeBookmarks(const QStringList &paths);
    void moveNativeBookmarkInto(const QString &sourcePath, const QString &targetPath);
    void moveNativeBookmarkRelative(const QString &sourcePath, const QString &targetPath, const QString &command);
    void moveNativeBookmarksInto(const QStringList &sourcePaths, const QString &targetPath);
    void moveNativeBookmarksRelative(const QStringList &sourcePaths, const QString &targetPath, const QString &command);

    Okular::Document *m_document;
    QTreeView *m_treeView;
    KTreeViewSearchLine *m_searchLine;
    TOCModel *m_model;
    QPoint m_dragStartPosition;
    QStringList m_dragSourcePaths;
    QPersistentModelIndex m_multiSelectionPressIndex;
    bool m_skipNextCustomContextMenu = false;
    QHash<QString, QString> m_nativeBookmarkOriginalBackups;
};

#endif
