/*
    SPDX-FileCopyrightText: 2026 Ricardo Kraft

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef OKULAR_PDFEDITMODEL_H
#define OKULAR_PDFEDITMODEL_H

#include <QColor>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>

class PdfEditItem
{
public:
    enum class Type {
        TextBox,
        Shape,
        Image,
        Freehand,
        Whiteout,
        Redaction,
    };

    enum class Origin {
        Overlay,
        Imported,
    };

    int id = 0;
    Type type = Type::Shape;
    Origin origin = Origin::Overlay;
    int page = 1;
    QRectF rect;
    QRectF pdfRect;
    QRectF originalRect;
    QRectF originalPdfRect;
    double rotation = 0.0;
    int viewRotation = 0;
    double opacity = 1.0;
    int zOrder = 0;
    QString shape = QStringLiteral("rectangle");
    QString text;
    QString imagePath;
    QRectF imageCrop = QRectF(0, 0, 1, 1);
    bool imageEdited = false;
    QString fontFamily = QStringLiteral("Helvetica");
    QString fontStyleName;
    int fontWeight = 400;
    bool fontItalic = false;
    bool fontUnderline = false;
    bool fontStrikeOut = false;
    double fontSize = 18.0;
    QColor strokeColor = QColor(Qt::black);
    QColor fillColor = QColor(Qt::transparent);
    double lineWidth = 1.5;
    QColor originalStrokeColor = QColor(Qt::transparent);
    QColor originalFillColor = QColor(Qt::transparent);
    double originalLineWidth = 1.5;
    int groupId = 0;
    int sourceOperationIndex = -1;
    int streamOperationIndex = -1;
    QList<int> streamOperationIndexes;
    bool groupedText = false;
    QString originalText;
    bool editableImportedText = false;
    bool textEdited = false;
    bool textStyleEdited = false;
    bool editableImportedShape = false;
    bool shapeEdited = false;
    bool geometryEdited = false;
    bool removed = false;
    QString editWarning;
    QString textOperator;
    QString fontResource;
    QString fontBaseName;
    QString encodedText;
    QString embeddedFontPolicy;
    QString embeddedFontFileSubtype;
    bool fontIsCidfont = false;
    QString fontFileSha256;
    QList<int> embeddedGlyphUnicodes;
    bool textRebakeAvailable = false;
    QString shapeEditKind;
    QList<int> pathOperationIndexes;
    int paintOperationIndex = -1;
    QString paintOperator;
    QImage previewImage;
    QJsonObject originalObject;
    QList<QPointF> points;

    QRectF normalizedRect() const;
    bool isImported() const;
    bool isEditableOverlay() const;
    bool isEditableImportedText() const;
    bool isEditableImportedShape() const;
    bool canMove() const;
    bool canDelete() const;
    bool canResize() const;
    bool canEditText() const;
    bool canTransformImage() const;
    bool hasPendingImportedImageEdit() const;
    QImage transformedImagePreview() const;
    bool hasPendingImportedDeletion() const;
    bool hasPendingImportedTextEdit() const;
    bool hasPendingImportedTextRebake() const;
    bool hasPendingImportedVisualTextEdit() const;
    bool hasPendingImportedShapeEdit() const;
    bool hasPendingImportedNativeMove() const;
    bool hasPendingImportedVisualMove() const;
    QList<int> nativeMoveStreamIndexes() const;
    bool contains(int pageNumber, const QPointF &normalizedPoint) const;
    QJsonObject toOperation() const;
    QJsonObject toOriginalTextOperation() const;
    QJsonObject toOriginalTextRebakeOperation() const;
    QJsonObject toOriginalShapeOperation() const;
    QJsonObject toOriginalDeleteOperation() const;
    QJsonObject toOriginalVisualOperation(const QString &action) const;
    static PdfEditItem fromOperation(const QJsonObject &operation);
    static PdfEditItem fromInspectionObject(const QJsonObject &object);
};

class PdfEditModel
{
public:
    void clear();

    bool isDirty() const;
    bool isEmpty() const;
    bool hasSelection() const;
    bool hasEditableOverlays() const;
    bool hasPendingOperations() const;
    bool hasPendingImportedTextEdits() const;
    bool hasPendingImportedShapeEdits() const;
    QList<int> pagesWithPendingImportedTextEdits() const;
    QList<int> pagesWithPendingImportedEdits() const;
    bool hasEditableOverlaySelection() const;
    int selectedEditableOverlayCount() const;

    const QList<PdfEditItem> &items() const;
    QList<PdfEditItem> itemsForPage(int pageNumber) const;

    int selectedId() const;
    QList<int> selectedIds() const;
    const PdfEditItem *selectedItem() const;
    PdfEditItem *selectedItem();
    PdfEditItem *itemById(int id);
    const PdfEditItem *itemById(int id) const;

    int addItem(PdfEditItem item);
    bool importObjectsFromInspection(const QJsonObject &inspection);
    bool removeSelected();
    bool replaceSelectedImage(const QString &imagePath);
    bool cropSelectedImage(const QRectF &visualCrop);
    bool rotateSelectedImage(int degrees, const QSizeF &pageSize);
    bool duplicateSelected();
    bool removeItem(int id);
    bool moveSelectedBy(const QPointF &delta);
    bool moveSelectedToPage(int pageNumber, const QRectF &activeRect);
    bool setSelectedRect(const QRectF &rect);
    bool setSelectedText(const QString &text);
    bool setItemText(int id, const QString &text);
    bool setSelectedFont(const QString &fontFamily, const QString &fontStyleName, int fontWeight, bool italic, bool underline, bool strikeOut, double fontSize);
    bool setSelectedStrokeColor(const QColor &color);
    bool setSelectedFillColor(const QColor &color);
    bool setSelectedLineWidth(double lineWidth);
    bool applyStyleToSelected(const PdfEditItem &styleSource);
    bool bringSelectedToFront();
    bool sendSelectedToBack();
    bool groupSelected();
    bool ungroupSelected();
    bool hasSelectedGroup() const;
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;
    void markClean();
    bool commitAppliedOperations();
    bool clearEditableOverlays();
    bool clearPendingOperations();
    void beginBatchChange();
    void endBatchChange();
    bool selectItem(int id);
    bool toggleItemSelection(int id);
    bool activateSelectedItem(int id);
    bool selectItemOrGroup(int id);
    bool toggleItemOrGroupSelection(int id);
    bool selectAll();
    void clearSelection();
    int itemAt(int pageNumber, const QPointF &normalizedPoint) const;

    QJsonObject selectedItemsJson() const;
    bool pasteItemsFromJson(const QJsonObject &payload, int targetPage, const QPointF &targetTopLeft);
    QStringList pendingOperationDescriptions() const;
    QJsonObject operationsJson() const;

private:
    struct State {
        QList<PdfEditItem> items;
        int nextId = 1;
        int nextGroupId = 1;
        int selectedId = 0;
        QList<int> selectedIds;
    };

    State captureState() const;
    void restoreState(const State &state);
    void pushUndoState();
    void recordChange();
    int nextZOrder() const;
    int minimumZOrder() const;
    QList<int> idsForGroup(int groupId) const;
    QList<int> selectedEditableOverlayIds() const;
    QList<int> selectedMovableIds() const;
    QList<int> selectedStyleEditableIds() const;
    void selectIds(const QList<int> &ids, int activeId);
    static QRectF clampedRect(const QRectF &rect);

    QList<PdfEditItem> m_items;
    int m_nextId = 1;
    int m_nextGroupId = 1;
    int m_selectedId = 0;
    QList<int> m_selectedIds;
    bool m_dirty = false;
    bool m_batchChangeActive = false;
    QList<State> m_undoStack;
    QList<State> m_redoStack;
};

#endif
