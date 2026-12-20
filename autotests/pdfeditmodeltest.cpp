/*
    SPDX-FileCopyrightText: 2026 Ricardo Kraft

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../part/pdfeditmodel.h"

#include <QBuffer>

#include <QImage>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QTest>

class PdfEditModelTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void appliedImageEditsAdvanceBaselineAndDiscardRestoresOriginal();
    void imageCropRotationUndoAndClipboard();
    void importedImageTransformUsesNativeOperation();
    void importedTextFormattingIsPersistedAndDiscardable();
    void unchangedFontDoesNotDirtyAndMultiSelectionFormatsTogether();
    void operationsAreSortedAndSerializedForHelper();
    void undoRedoPreserveSelectionAndDirtyState();
    void rectanglesAreClampedBeforeHitTestingAndSerialization();
    void viewRotationIsSerializedForHelper();
    void multiSelectionMovesDeletesAndUndoRestoresAsOneOperation();
    void selectAllSelectsEveryOverlayWithoutDirtyingDocument();
    void clipboardRoundTripPreservesStylesAndPastesOnTargetPage();
    void draggingSelectionToAnotherPagePreservesRelativeOffsets();
    void groupedSelectionBehavesAsOneOperationalUnit();
    void textFontWeightsUseQt6ScaleAndLegacyFallback();
    void styleApplicationUpdatesEverySelectedOverlay();
    void pendingOperationDescriptionsSummarizeQueuedOverlays();
    void importedInspectionObjectsAreMappedAndEditableTextIsSerialized();
    void importedInspectionPreviewImageIsDecodedForVisualDragging();
    void importedOriginalObjectsCanMoveAndDeleteWhenHelperCanTargetThem();
    void complexImportedShapeMoveFallsBackToVisualOriginalObject();
    void importedImageReplacementSerializesDeletionAndOverlayImage();
    void importedEmbeddedSubsetTextUsesRebakeWhenGlyphSetAllowsIt();
};

void PdfEditModelTest::appliedImageEditsAdvanceBaselineAndDiscardRestoresOriginal()
{
    PdfEditModel model;
    QJsonObject object {{QStringLiteral("type"), QStringLiteral("image")},
                        {QStringLiteral("page"), 1},
                        {QStringLiteral("rect"), QJsonArray {.2, .2, .6, .4}},
                        {QStringLiteral("sourceOperationIndex"), 3},
                        {QStringLiteral("imageName"), QStringLiteral("/Im0")},
                        {QStringLiteral("imageTransformable"), true}};
    QVERIFY(model.importObjectsFromInspection(QJsonObject {{QStringLiteral("ok"), true}, {QStringLiteral("page"), 1}, {QStringLiteral("objects"), QJsonArray {object}}}));
    model.selectItem(model.items().first().id);
    const QRectF originalRect = model.selectedItem()->rect;
    QVERIFY(model.cropSelectedImage(QRectF(.5, 0, .5, 1)));
    QVERIFY(model.clearPendingOperations());
    QCOMPARE(model.selectedItem()->rect, originalRect);
    QCOMPARE(model.selectedItem()->imageCrop, QRectF(0, 0, 1, 1));
    QVERIFY(!model.hasPendingOperations());
    QVERIFY(model.rotateSelectedImage(90, QSizeF(200, 300)));
    QVERIFY(model.commitAppliedOperations());
    QVERIFY(model.items().isEmpty());
    QVERIFY(!model.canUndo());
    QVERIFY(!model.isDirty());
    PdfEditItem overlay;
    overlay.type = PdfEditItem::Type::Image;
    overlay.rect = originalRect;
    model.addItem(overlay);
    QVERIFY(!model.commitAppliedOperations());
    QCOMPARE(model.items().size(), 1);
    QVERIFY(!model.isDirty());
}

void PdfEditModelTest::imageCropRotationUndoAndClipboard()
{
    PdfEditModel model;
    PdfEditItem item;
    item.type = PdfEditItem::Type::Image;
    item.rect = QRectF(.2, .2, .4, .2);
    item.imagePath = QStringLiteral("image.png");
    model.addItem(item);
    QVERIFY(model.cropSelectedImage(QRectF(.5, 0, .5, 1)));
    QCOMPARE(model.selectedItem()->imageCrop, QRectF(.5, 0, .5, 1));
    QCOMPARE(model.selectedItem()->rect, QRectF(.4, .2, .2, .2));
    QVERIFY(model.rotateSelectedImage(90, QSizeF(200, 300)));
    QCOMPARE(model.selectedItem()->rotation, 90.0);
    QVERIFY(qAbs(model.selectedItem()->rect.width() - .3) < 1e-8);
    QVERIFY(qAbs(model.selectedItem()->rect.height() - 2.0 / 15) < 1e-8);
    const auto operation = model.selectedItem()->toOperation();
    QCOMPARE(PdfEditItem::fromOperation(operation).imageCrop, model.selectedItem()->imageCrop);
    PdfEditModel pasted;
    QVERIFY(pasted.pasteItemsFromJson(model.selectedItemsJson(), 2, QPointF(.1, .1)));
    QCOMPARE(pasted.selectedItem()->imageCrop, model.selectedItem()->imageCrop);
    QCOMPARE(pasted.selectedItem()->rotation, 90.0);
    QVERIFY(model.undo());
    QCOMPARE(model.selectedItem()->rotation, 0.0);
    QVERIFY(model.undo());
    QCOMPARE(model.selectedItem()->imageCrop, QRectF(0, 0, 1, 1));
    QVERIFY(model.redo());
    QVERIFY(model.redo());
    QVERIFY(!model.cropSelectedImage(QRectF(-.1, 0, 1, 1)));
    QVERIFY(!model.rotateSelectedImage(45, QSizeF(200, 300)));
    // Crop in the current, rotated visual frame, composing with previous crop.
    QVERIFY(model.cropSelectedImage(QRectF(0, 0, .5, 1)));
    QCOMPARE(model.selectedItem()->imageCrop, QRectF(.5, .5, .5, .5));
}

void PdfEditModelTest::importedImageTransformUsesNativeOperation()
{
    PdfEditModel model;
    QJsonObject object {{QStringLiteral("type"), QStringLiteral("image")},
                        {QStringLiteral("page"), 1},
                        {QStringLiteral("rect"), QJsonArray {.2, .2, .6, .4}},
                        {QStringLiteral("sourceOperationIndex"), 3},
                        {QStringLiteral("streamOperationIndex"), 3},
                        {QStringLiteral("imageName"), QStringLiteral("/Im0")},
                        {QStringLiteral("imageTransformable"), true}};
    QVERIFY(model.importObjectsFromInspection(QJsonObject {{QStringLiteral("ok"), true}, {QStringLiteral("page"), 1}, {QStringLiteral("objects"), QJsonArray {object}}}));
    model.selectItem(model.items().first().id);
    QVERIFY(model.rotateSelectedImage(90, QSizeF(200, 300)));
    QVERIFY(model.hasPendingOperations());
    QVERIFY(model.pagesWithPendingImportedEdits().contains(1));
    const auto ops = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(ops.size(), 1);
    QCOMPARE(ops.first().toObject().value(QStringLiteral("type")).toString(), QStringLiteral("editOriginalImage"));
    QCOMPARE(ops.first().toObject().value(QStringLiteral("imageName")).toString(), QStringLiteral("/Im0"));
    QVERIFY(model.undo());
    QVERIFY(!model.hasPendingOperations());
}

void PdfEditModelTest::importedTextFormattingIsPersistedAndDiscardable()
{
    PdfEditModel model;
    QJsonObject object {{QStringLiteral("type"), QStringLiteral("text")},
                        {QStringLiteral("page"), 1},
                        {QStringLiteral("rect"), QJsonArray {.1, .1, .6, .4}},
                        {QStringLiteral("text"), QStringLiteral("Hello")},
                        {QStringLiteral("font"), QStringLiteral("Helvetica")},
                        {QStringLiteral("fontSize"), 12.0},
                        {QStringLiteral("editableText"), true},
                        {QStringLiteral("sourceOperationIndex"), 4},
                        {QStringLiteral("textOperator"), QStringLiteral("Tj")}};
    QVERIFY(model.importObjectsFromInspection(QJsonObject {{QStringLiteral("ok"), true}, {QStringLiteral("page"), 1}, {QStringLiteral("objects"), QJsonArray {object}}}));
    model.selectItem(model.items().first().id);
    QVERIFY(model.setSelectedFont(QStringLiteral("DejaVu Sans"), QStringLiteral("Bold"), 700, false, true, false, 24));
    QVERIFY(model.setSelectedText(QStringLiteral("Hello world")));
    const auto operations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(operations.size(), 2);
    const auto text = operations.last().toObject();
    QCOMPARE(text.value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(text.value(QStringLiteral("font")).toString(), QStringLiteral("DejaVu Sans"));
    QCOMPARE(text.value(QStringLiteral("fontSize")).toDouble(), 24.0);
    QVERIFY(text.value(QStringLiteral("underline")).toBool());
    QVERIFY(model.clearPendingOperations());
    QCOMPARE(model.selectedItem()->fontFamily, QStringLiteral("Helvetica"));
    QCOMPARE(model.selectedItem()->fontSize, 12.0);
    QCOMPARE(model.selectedItem()->text, QStringLiteral("Hello"));
    QVERIFY(!model.hasPendingOperations());
}

void PdfEditModelTest::unchangedFontDoesNotDirtyAndMultiSelectionFormatsTogether()
{
    PdfEditModel model;
    PdfEditItem item;
    item.type = PdfEditItem::Type::TextBox;
    item.text = QStringLiteral("Test");
    item.rect = QRectF(.1, .1, .4, .2);
    model.addItem(item);
    model.markClean();
    QVERIFY(!model.setSelectedFont(item.fontFamily, item.fontStyleName, item.fontWeight, item.fontItalic, item.fontUnderline, item.fontStrikeOut, item.fontSize));
    QVERIFY(!model.isDirty());
    model.addItem(item);
    model.selectAll();
    QVERIFY(model.setSelectedFont(QStringLiteral("DejaVu Sans"), QStringLiteral("Book"), 400, false, false, false, 36));
    for (const auto &text : model.items())
        QCOMPARE(text.fontSize, 36.0);
    QVERIFY(model.undo());
    for (const auto &text : model.items())
        QCOMPARE(text.fontSize, item.fontSize);
}

void PdfEditModelTest::operationsAreSortedAndSerializedForHelper()
{
    PdfEditModel model;

    PdfEditItem pageTwo;
    pageTwo.type = PdfEditItem::Type::TextBox;
    pageTwo.page = 2;
    pageTwo.rect = QRectF(0.1, 0.1, 0.3, 0.2);
    pageTwo.text = QStringLiteral("segunda pagina");
    model.addItem(pageTwo);

    PdfEditItem pageOne;
    pageOne.type = PdfEditItem::Type::Shape;
    pageOne.page = 1;
    pageOne.rect = QRectF(0.2, 0.2, 0.5, 0.4);
    pageOne.shape = QStringLiteral("rectangle");
    model.addItem(pageOne);

    QVERIFY(model.bringSelectedToFront());

    const QJsonArray operations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(operations.size(), 2);
    QCOMPARE(operations.at(0).toObject().value(QStringLiteral("page")).toInt(), 1);
    QCOMPARE(operations.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("shape"));
    QCOMPARE(operations.at(1).toObject().value(QStringLiteral("page")).toInt(), 2);
    QCOMPARE(operations.at(1).toObject().value(QStringLiteral("text")).toString(), QStringLiteral("segunda pagina"));
}

void PdfEditModelTest::undoRedoPreserveSelectionAndDirtyState()
{
    PdfEditModel model;
    PdfEditItem item;
    item.type = PdfEditItem::Type::TextBox;
    item.page = 1;
    item.rect = QRectF(0.1, 0.1, 0.4, 0.2);
    item.text = QStringLiteral("texto");

    const int id = model.addItem(item);
    QCOMPARE(model.selectedId(), id);
    QVERIFY(model.isDirty());
    QVERIFY(model.canUndo());

    QVERIFY(model.setSelectedText(QStringLiteral("texto alterado")));
    QCOMPARE(model.selectedItem()->text, QStringLiteral("texto alterado"));

    QVERIFY(model.undo());
    QCOMPARE(model.selectedId(), id);
    QCOMPARE(model.selectedItem()->text, QStringLiteral("texto"));
    QVERIFY(model.canRedo());
    QVERIFY(model.isDirty());

    QVERIFY(model.redo());
    QCOMPARE(model.selectedId(), id);
    QCOMPARE(model.selectedItem()->text, QStringLiteral("texto alterado"));
}

void PdfEditModelTest::rectanglesAreClampedBeforeHitTestingAndSerialization()
{
    PdfEditModel model;
    PdfEditItem item;
    item.type = PdfEditItem::Type::Shape;
    item.page = 3;
    item.rect = QRectF(-0.2, 0.9, 0.5, 0.4);

    const int id = model.addItem(item);
    QCOMPARE(model.itemAt(3, QPointF(0.01, 0.61)), id);
    QCOMPARE(model.itemAt(3, QPointF(0.99, 0.99)), 0);

    const QJsonArray rect = model.operationsJson()
                                .value(QStringLiteral("operations"))
                                .toArray()
                                .at(0)
                                .toObject()
                                .value(QStringLiteral("rect"))
                                .toArray();
    QCOMPARE(rect.at(0).toDouble(), 0.0);
    QCOMPARE(rect.at(1).toDouble(), 0.6);
    QCOMPARE(rect.at(2).toDouble(), 0.5);
    QCOMPARE(rect.at(3).toDouble(), 1.0);
}

void PdfEditModelTest::viewRotationIsSerializedForHelper()
{
    PdfEditModel model;
    PdfEditItem item;
    item.type = PdfEditItem::Type::TextBox;
    item.page = 1;
    item.rect = QRectF(0.1, 0.2, 0.3, 0.1);
    item.text = QStringLiteral("rotacionado");
    item.viewRotation = 180;

    model.addItem(item);

    const QJsonObject operation = model.operationsJson()
                                      .value(QStringLiteral("operations"))
                                      .toArray()
                                      .at(0)
                                      .toObject();
    QCOMPARE(operation.value(QStringLiteral("viewRotation")).toInt(), 180);
}

void PdfEditModelTest::multiSelectionMovesDeletesAndUndoRestoresAsOneOperation()
{
    PdfEditModel model;

    PdfEditItem first;
    first.type = PdfEditItem::Type::Shape;
    first.page = 1;
    first.rect = QRectF(0.10, 0.10, 0.20, 0.20);
    const int firstId = model.addItem(first);

    PdfEditItem second;
    second.type = PdfEditItem::Type::TextBox;
    second.page = 1;
    second.rect = QRectF(0.40, 0.20, 0.20, 0.10);
    second.text = QStringLiteral("lote");
    const int secondId = model.addItem(second);

    QVERIFY(model.selectItem(firstId));
    QVERIFY(model.toggleItemSelection(secondId));
    QCOMPARE(model.selectedIds(), QList<int>({firstId, secondId}));

    QVERIFY(model.moveSelectedBy(QPointF(0.05, 0.10)));
    QCOMPARE(model.itemById(firstId)->normalizedRect(), QRectF(0.15, 0.20, 0.20, 0.20));
    QCOMPARE(model.itemById(secondId)->normalizedRect(), QRectF(0.45, 0.30, 0.20, 0.10));

    QVERIFY(model.undo());
    QCOMPARE(model.selectedIds(), QList<int>({firstId, secondId}));
    QCOMPARE(model.itemById(firstId)->normalizedRect(), QRectF(0.10, 0.10, 0.20, 0.20));
    QCOMPARE(model.itemById(secondId)->normalizedRect(), QRectF(0.40, 0.20, 0.20, 0.10));

    QVERIFY(model.redo());
    QVERIFY(model.removeSelected());
    QVERIFY(!model.itemById(firstId));
    QVERIFY(!model.itemById(secondId));

    QVERIFY(model.undo());
    QCOMPARE(model.selectedIds(), QList<int>({firstId, secondId}));
    QVERIFY(model.itemById(firstId));
    QVERIFY(model.itemById(secondId));
}

void PdfEditModelTest::selectAllSelectsEveryOverlayWithoutDirtyingDocument()
{
    PdfEditModel model;

    PdfEditItem first;
    first.type = PdfEditItem::Type::Shape;
    first.page = 2;
    first.rect = QRectF(0.10, 0.10, 0.20, 0.20);
    const int firstId = model.addItem(first);

    PdfEditItem second;
    second.type = PdfEditItem::Type::TextBox;
    second.page = 1;
    second.rect = QRectF(0.30, 0.10, 0.20, 0.10);
    second.text = QStringLiteral("texto");
    const int secondId = model.addItem(second);

    model.clearSelection();
    const bool dirtyBeforeSelectAll = model.isDirty();
    QVERIFY(model.selectAll());
    QCOMPARE(model.isDirty(), dirtyBeforeSelectAll);
    QCOMPARE(model.selectedIds(), QList<int>({secondId, firstId}));
    QCOMPARE(model.selectedId(), firstId);
    QVERIFY(model.activateSelectedItem(firstId));
    QCOMPARE(model.selectedId(), firstId);
}

void PdfEditModelTest::clipboardRoundTripPreservesStylesAndPastesOnTargetPage()
{
    PdfEditModel model;

    PdfEditItem text;
    text.type = PdfEditItem::Type::TextBox;
    text.page = 1;
    text.rect = QRectF(0.10, 0.20, 0.20, 0.10);
    text.text = QStringLiteral("copiado");
    text.fontFamily = QStringLiteral("Times");
    text.fontSize = 18.0;
    text.strokeColor = QColor(QStringLiteral("#cc0000"));
    const int textId = model.addItem(text);

    PdfEditItem box;
    box.type = PdfEditItem::Type::Shape;
    box.page = 1;
    box.rect = QRectF(0.40, 0.25, 0.30, 0.20);
    box.shape = QStringLiteral("ellipse");
    box.strokeColor = QColor(QStringLiteral("#0033ff"));
    box.fillColor = QColor(QStringLiteral("#eeeeaa"));
    box.lineWidth = 2.5;
    const int boxId = model.addItem(box);

    QVERIFY(model.selectItem(textId));
    QVERIFY(model.toggleItemSelection(boxId));

    const QJsonObject clipboard = model.selectedItemsJson();
    QCOMPARE(clipboard.value(QStringLiteral("version")).toInt(), 1);
    QCOMPARE(clipboard.value(QStringLiteral("items")).toArray().size(), 2);

    QVERIFY(model.pasteItemsFromJson(clipboard, 3, QPointF(0.20, 0.10)));
    QCOMPARE(model.items().size(), 4);
    QCOMPARE(model.selectedIds().size(), 2);

    const PdfEditItem *activePasted = model.selectedItem();
    QVERIFY(activePasted);
    QCOMPARE(activePasted->page, 3);
    QCOMPARE(activePasted->type, PdfEditItem::Type::Shape);

    const QList<PdfEditItem> pageThreeItems = model.itemsForPage(3);
    QCOMPARE(pageThreeItems.size(), 2);
    const PdfEditItem &firstPasted = pageThreeItems.at(0);
    const PdfEditItem &secondPasted = pageThreeItems.at(1);
    QCOMPARE(firstPasted.type, PdfEditItem::Type::TextBox);
    QCOMPARE(firstPasted.text, QStringLiteral("copiado"));
    QCOMPARE(firstPasted.fontFamily, QStringLiteral("Times"));
    QCOMPARE(firstPasted.fontSize, 18.0);
    QCOMPARE(firstPasted.strokeColor, QColor(QStringLiteral("#cc0000")));
    QCOMPARE(firstPasted.normalizedRect(), QRectF(0.20, 0.10, 0.20, 0.10));
    QCOMPARE(secondPasted.type, PdfEditItem::Type::Shape);
    QCOMPARE(secondPasted.shape, QStringLiteral("ellipse"));
    QCOMPARE(secondPasted.strokeColor, QColor(QStringLiteral("#0033ff")));
    QCOMPARE(secondPasted.fillColor, QColor(QStringLiteral("#eeeeaa")));
    QCOMPARE(secondPasted.lineWidth, 2.5);
    QCOMPARE(secondPasted.normalizedRect(), QRectF(0.50, 0.15, 0.30, 0.20));
}

void PdfEditModelTest::draggingSelectionToAnotherPagePreservesRelativeOffsets()
{
    PdfEditModel model;

    PdfEditItem first;
    first.type = PdfEditItem::Type::Shape;
    first.page = 1;
    first.rect = QRectF(0.10, 0.10, 0.20, 0.10);
    const int firstId = model.addItem(first);

    PdfEditItem second;
    second.type = PdfEditItem::Type::Shape;
    second.page = 1;
    second.rect = QRectF(0.40, 0.20, 0.10, 0.10);
    const int secondId = model.addItem(second);

    QVERIFY(model.selectItem(firstId));
    QVERIFY(model.toggleItemSelection(secondId));
    QCOMPARE(model.selectedId(), secondId);

    QVERIFY(model.moveSelectedToPage(4, QRectF(0.50, 0.55, 0.10, 0.10)));
    QCOMPARE(model.itemById(firstId)->page, 4);
    QCOMPARE(model.itemById(secondId)->page, 4);
    QCOMPARE(model.itemById(firstId)->normalizedRect(), QRectF(0.20, 0.45, 0.20, 0.10));
    QCOMPARE(model.itemById(secondId)->normalizedRect(), QRectF(0.50, 0.55, 0.10, 0.10));

    QVERIFY(model.undo());
    QCOMPARE(model.itemById(firstId)->page, 1);
    QCOMPARE(model.itemById(secondId)->page, 1);
    QCOMPARE(model.selectedIds(), QList<int>({firstId, secondId}));
}

void PdfEditModelTest::groupedSelectionBehavesAsOneOperationalUnit()
{
    PdfEditModel model;

    PdfEditItem first;
    first.type = PdfEditItem::Type::Shape;
    first.page = 1;
    first.rect = QRectF(0.10, 0.10, 0.20, 0.10);
    const int firstId = model.addItem(first);

    PdfEditItem second;
    second.type = PdfEditItem::Type::TextBox;
    second.page = 1;
    second.rect = QRectF(0.35, 0.10, 0.20, 0.10);
    second.text = QStringLiteral("grupo");
    const int secondId = model.addItem(second);

    PdfEditItem third;
    third.type = PdfEditItem::Type::Shape;
    third.page = 1;
    third.rect = QRectF(0.70, 0.10, 0.10, 0.10);
    const int thirdId = model.addItem(third);

    QVERIFY(model.selectItem(firstId));
    QVERIFY(model.toggleItemSelection(secondId));
    QVERIFY(model.groupSelected());
    QVERIFY(model.hasSelectedGroup());

    model.clearSelection();
    QVERIFY(model.selectItemOrGroup(secondId));
    QCOMPARE(model.selectedId(), secondId);
    QCOMPARE(model.selectedIds(), QList<int>({firstId, secondId}));

    QVERIFY(model.moveSelectedBy(QPointF(0.05, 0.02)));
    QCOMPARE(model.itemById(firstId)->normalizedRect(), QRectF(0.15, 0.12, 0.20, 0.10));
    QCOMPARE(model.itemById(secondId)->normalizedRect(), QRectF(0.40, 0.12, 0.20, 0.10));
    QCOMPARE(model.itemById(thirdId)->normalizedRect(), QRectF(0.70, 0.10, 0.10, 0.10));

    QVERIFY(model.ungroupSelected());
    QVERIFY(!model.hasSelectedGroup());
    model.clearSelection();
    QVERIFY(model.selectItemOrGroup(firstId));
    QCOMPARE(model.selectedIds(), QList<int>({firstId}));
}

void PdfEditModelTest::styleApplicationUpdatesEverySelectedOverlay()
{
    PdfEditModel model;

    PdfEditItem text;
    text.type = PdfEditItem::Type::TextBox;
    text.page = 1;
    text.rect = QRectF(0.10, 0.10, 0.20, 0.10);
    text.text = QStringLiteral("texto");
    const int textId = model.addItem(text);

    PdfEditItem shape;
    shape.type = PdfEditItem::Type::Shape;
    shape.page = 1;
    shape.rect = QRectF(0.40, 0.10, 0.20, 0.10);
    const int shapeId = model.addItem(shape);

    QVERIFY(model.selectItem(textId));
    QVERIFY(model.toggleItemSelection(shapeId));

    PdfEditItem style;
    style.fontFamily = QStringLiteral("Times");
    style.fontSize = 18.0;
    style.strokeColor = QColor(QStringLiteral("#0066aa"));
    style.fillColor = QColor(QStringLiteral("#ffeecc"));
    style.lineWidth = 3.5;
    QVERIFY(model.applyStyleToSelected(style));

    QCOMPARE(model.itemById(textId)->fontFamily, QStringLiteral("Times"));
    QCOMPARE(model.itemById(textId)->fontSize, 18.0);
    QCOMPARE(model.itemById(textId)->strokeColor, QColor(QStringLiteral("#0066aa")));
    QCOMPARE(model.itemById(shapeId)->strokeColor, QColor(QStringLiteral("#0066aa")));
    QCOMPARE(model.itemById(shapeId)->fillColor, QColor(QStringLiteral("#ffeecc")));
    QCOMPARE(model.itemById(shapeId)->lineWidth, 3.5);
}

void PdfEditModelTest::textFontWeightsUseQt6ScaleAndLegacyFallback()
{
    PdfEditModel model;

    PdfEditItem text;
    text.type = PdfEditItem::Type::TextBox;
    text.page = 1;
    text.rect = QRectF(0.10, 0.10, 0.20, 0.10);
    text.text = QStringLiteral("texto");
    text.fontWeight = 400;
    const int textId = model.addItem(text);

    QJsonObject operation = model.operationsJson().value(QStringLiteral("operations")).toArray().first().toObject();
    QCOMPARE(operation.value(QStringLiteral("fontWeight")).toInt(), 400);
    QCOMPARE(operation.value(QStringLiteral("bold")).toBool(), false);

    QVERIFY(model.selectItem(textId));
    QVERIFY(model.setSelectedFont(QStringLiteral("DejaVu Sans"), QStringLiteral("Bold"), 700, false, true, false, 16.0));
    operation = model.operationsJson().value(QStringLiteral("operations")).toArray().first().toObject();
    QCOMPARE(operation.value(QStringLiteral("fontWeight")).toInt(), 700);
    QCOMPARE(operation.value(QStringLiteral("bold")).toBool(), true);
    QCOMPARE(operation.value(QStringLiteral("underline")).toBool(), true);

    QJsonObject legacy;
    legacy.insert(QStringLiteral("type"), QStringLiteral("text"));
    legacy.insert(QStringLiteral("text"), QStringLiteral("legado"));
    legacy.insert(QStringLiteral("fontWeight"), 75);
    QCOMPARE(PdfEditItem::fromOperation(legacy).fontWeight, 700);
    legacy.insert(QStringLiteral("fontWeight"), 50);
    QCOMPARE(PdfEditItem::fromOperation(legacy).fontWeight, 400);
}

void PdfEditModelTest::pendingOperationDescriptionsSummarizeQueuedOverlays()
{
    PdfEditModel model;

    PdfEditItem text;
    text.type = PdfEditItem::Type::TextBox;
    text.page = 2;
    text.rect = QRectF(0.10, 0.10, 0.20, 0.10);
    text.text = QStringLiteral("Lorem ipsum dolor sit amet, consectetur adipiscing elit");
    model.addItem(text);

    PdfEditItem redaction;
    redaction.type = PdfEditItem::Type::Redaction;
    redaction.page = 1;
    redaction.rect = QRectF(0.20, 0.20, 0.30, 0.10);
    model.addItem(redaction);

    const QStringList descriptions = model.pendingOperationDescriptions();
    QCOMPARE(descriptions.size(), 2);
    QCOMPARE(descriptions.at(0), QStringLiteral("Página 1: redaction"));
    QVERIFY(descriptions.at(1).startsWith(QStringLiteral("Página 2: texto — Lorem ipsum")));
    QVERIFY(descriptions.at(1).size() < 80);
}

void PdfEditModelTest::importedInspectionObjectsAreMappedAndEditableTextIsSerialized()
{
    PdfEditModel model;

    QJsonArray objects;
    objects.append(QJsonObject {
        {QStringLiteral("id"), 1},
        {QStringLiteral("type"), QStringLiteral("text")},
        {QStringLiteral("source"), QStringLiteral("original")},
        {QStringLiteral("sourceOperationIndex"), 7},
        {QStringLiteral("page"), 2},
        {QStringLiteral("zOrder"), 0},
        {QStringLiteral("rect"), QJsonArray {0.10, 0.10, 0.35, 0.18}},
        {QStringLiteral("pdfRect"), QJsonArray {20.0, 246.0, 50.0, 20.0}},
        {QStringLiteral("text"), QStringLiteral("Texto importado")},
        {QStringLiteral("font"), QStringLiteral("Helvetica")},
        {QStringLiteral("fontResource"), QStringLiteral("/F1")},
        {QStringLiteral("fontBaseName"), QStringLiteral("Helvetica")},
        {QStringLiteral("textOperator"), QStringLiteral("Tj")},
        {QStringLiteral("encodedText"), QStringLiteral("Texto importado")},
        {QStringLiteral("streamOperationIndex"), 7},
        {QStringLiteral("editableText"), true},
        {QStringLiteral("fontSize"), 13.0},
        {QStringLiteral("color"), QStringLiteral("#112233")},
    });
    objects.append(QJsonObject {
        {QStringLiteral("id"), 2},
        {QStringLiteral("type"), QStringLiteral("shape")},
        {QStringLiteral("shape"), QStringLiteral("rectangle")},
        {QStringLiteral("source"), QStringLiteral("original")},
        {QStringLiteral("sourceOperationIndex"), 12},
        {QStringLiteral("page"), 2},
        {QStringLiteral("zOrder"), 1},
        {QStringLiteral("rect"), QJsonArray {0.20, 0.30, 0.55, 0.48}},
        {QStringLiteral("pdfRect"), QJsonArray {40.0, 156.0, 70.0, 54.0}},
        {QStringLiteral("strokeColor"), QStringLiteral("#445566")},
        {QStringLiteral("fillColor"), QStringLiteral("#ddeeff")},
        {QStringLiteral("lineWidth"), 2.5},
        {QStringLiteral("editableShape"), true},
        {QStringLiteral("shapeEditKind"), QStringLiteral("rectangleRe")},
        {QStringLiteral("pathOperationIndexes"), QJsonArray {12}},
        {QStringLiteral("paintOperationIndex"), 13},
        {QStringLiteral("paintOperator"), QStringLiteral("B")},
        {QStringLiteral("shapeCtm"), QJsonArray {1, 0, 0, 1, 0, 0}},
    });
    objects.append(QJsonObject {
        {QStringLiteral("id"), 3},
        {QStringLiteral("type"), QStringLiteral("shape")},
        {QStringLiteral("shape"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("original")},
        {QStringLiteral("sourceOperationIndex"), 18},
        {QStringLiteral("page"), 2},
        {QStringLiteral("zOrder"), 2},
        {QStringLiteral("rect"), QJsonArray {0.12, 0.62, 0.82, 0.68}},
        {QStringLiteral("pdfRect"), QJsonArray {24.0, 96.0, 140.0, 18.0}},
        {QStringLiteral("strokeColor"), QStringLiteral("#aa0000")},
        {QStringLiteral("lineWidth"), 3.0},
    });
    objects.append(QJsonObject {
        {QStringLiteral("id"), 4},
        {QStringLiteral("type"), QStringLiteral("image")},
        {QStringLiteral("source"), QStringLiteral("original")},
        {QStringLiteral("sourceOperationIndex"), 22},
        {QStringLiteral("page"), 2},
        {QStringLiteral("zOrder"), 3},
        {QStringLiteral("rect"), QJsonArray {0.40, 0.70, 0.70, 0.88}},
        {QStringLiteral("pdfRect"), QJsonArray {80.0, 36.0, 60.0, 54.0}},
        {QStringLiteral("imageName"), QStringLiteral("/Im1")},
        {QStringLiteral("imageWidth"), 5},
        {QStringLiteral("imageHeight"), 4},
    });
    objects.append(QJsonObject {
        {QStringLiteral("id"), 5},
        {QStringLiteral("type"), QStringLiteral("text")},
        {QStringLiteral("source"), QStringLiteral("original")},
        {QStringLiteral("sourceOperationIndex"), 30},
        {QStringLiteral("page"), 2},
        {QStringLiteral("zOrder"), 4},
        {QStringLiteral("rect"), QJsonArray {0.10, 0.90, 0.35, 0.96}},
        {QStringLiteral("pdfRect"), QJsonArray {20.0, 12.0, 50.0, 18.0}},
        {QStringLiteral("text"), QStringLiteral("Texto nao editavel")},
        {QStringLiteral("font"), QStringLiteral("CustomFont")},
        {QStringLiteral("fontResource"), QStringLiteral("/F2")},
        {QStringLiteral("fontBaseName"), QStringLiteral("CustomFont")},
        {QStringLiteral("textOperator"), QStringLiteral("Tj")},
        {QStringLiteral("editableText"), false},
        {QStringLiteral("editWarning"), QStringLiteral("text font is not a simple Base14 Type1 font")},
        {QStringLiteral("fontSize"), 12.0},
        {QStringLiteral("color"), QStringLiteral("#334455")},
    });

    const QJsonObject inspection {
        {QStringLiteral("ok"), true},
        {QStringLiteral("version"), 1},
        {QStringLiteral("page"), 2},
        {QStringLiteral("objects"), objects},
    };
    QVERIFY(model.importObjectsFromInspection(inspection));
    QVERIFY(!model.isDirty());
    QVERIFY(!model.canUndo());
    QCOMPARE(model.items().size(), 5);
    QCOMPARE(model.operationsJson().value(QStringLiteral("operations")).toArray().size(), 0);
    QCOMPARE(model.pendingOperationDescriptions().size(), 0);
    QVERIFY(!model.hasEditableOverlays());
    QVERIFY(!model.hasPendingOperations());
    QVERIFY(!model.hasPendingImportedTextEdits());
    QVERIFY(!model.hasEditableOverlaySelection());
    QCOMPARE(model.selectedEditableOverlayCount(), 0);

    const QList<PdfEditItem> importedItems = model.itemsForPage(2);
    QCOMPARE(importedItems.size(), 5);
    const PdfEditItem &text = importedItems.at(0);
    QVERIFY(text.isImported());
    QVERIFY(!text.isEditableOverlay());
    QVERIFY(text.isEditableImportedText());
    QVERIFY(text.canEditText());
    QVERIFY(text.canResize());
    QVERIFY(!text.hasPendingImportedTextEdit());
    QCOMPARE(text.type, PdfEditItem::Type::TextBox);
    QCOMPARE(text.normalizedRect(), QRectF(0.10, 0.10, 0.25, 0.08));
    QCOMPARE(text.pdfRect, QRectF(20.0, 246.0, 50.0, 20.0));
    QCOMPARE(text.sourceOperationIndex, 7);
    QCOMPARE(text.streamOperationIndex, 7);
    QCOMPARE(text.text, QStringLiteral("Texto importado"));
    QCOMPARE(text.originalText, QStringLiteral("Texto importado"));
    QCOMPARE(text.textOperator, QStringLiteral("Tj"));
    QCOMPARE(text.fontResource, QStringLiteral("/F1"));
    QCOMPARE(text.fontBaseName, QStringLiteral("Helvetica"));
    QCOMPARE(text.encodedText, QStringLiteral("Texto importado"));
    QCOMPARE(text.fontFamily, QStringLiteral("Helvetica"));
    QCOMPARE(text.fontSize, 13.0);
    QCOMPARE(text.strokeColor, QColor(QStringLiteral("#112233")));
    QCOMPARE(text.originalObject.value(QStringLiteral("id")).toInt(), 1);

    const PdfEditItem &rectangle = importedItems.at(1);
    const int rectangleId = rectangle.id;
    QCOMPARE(rectangle.type, PdfEditItem::Type::Shape);
    QCOMPARE(rectangle.shape, QStringLiteral("rectangle"));
    QCOMPARE(rectangle.strokeColor, QColor(QStringLiteral("#445566")));
    QCOMPARE(rectangle.fillColor, QColor(QStringLiteral("#ddeeff")));
    QCOMPARE(rectangle.lineWidth, 2.5);
    QCOMPARE(rectangle.originalRect, QRectF(0.20, 0.30, 0.35, 0.18));
    QCOMPARE(rectangle.originalPdfRect, QRectF(40.0, 156.0, 70.0, 54.0));
    QCOMPARE(rectangle.originalStrokeColor, QColor(QStringLiteral("#445566")));
    QCOMPARE(rectangle.originalFillColor, QColor(QStringLiteral("#ddeeff")));
    QCOMPARE(rectangle.originalLineWidth, 2.5);
    QVERIFY(rectangle.isEditableImportedShape());
    QVERIFY(rectangle.canResize());
    QVERIFY(!rectangle.hasPendingImportedShapeEdit());
    QCOMPARE(rectangle.shapeEditKind, QStringLiteral("rectangleRe"));
    QCOMPARE(rectangle.pathOperationIndexes, QList<int>({12}));
    QCOMPARE(rectangle.paintOperationIndex, 13);
    QCOMPARE(rectangle.paintOperator, QStringLiteral("B"));

    const PdfEditItem &line = importedItems.at(2);
    QCOMPARE(line.shape, QStringLiteral("line"));
    QCOMPARE(line.sourceOperationIndex, 18);
    QVERIFY(!line.isEditableImportedShape());
    QVERIFY(!line.hasPendingImportedShapeEdit());

    const PdfEditItem &image = importedItems.at(3);
    QCOMPARE(image.type, PdfEditItem::Type::Image);
    QCOMPARE(image.imagePath, QStringLiteral("/Im1"));
    QCOMPARE(image.originalObject.value(QStringLiteral("imageWidth")).toInt(), 5);

    QVERIFY(model.selectItem(text.id));
    QVERIFY(model.hasSelection());
    QVERIFY(!model.hasEditableOverlaySelection());
    QCOMPARE(model.selectedEditableOverlayCount(), 0);
    QCOMPARE(model.selectedItemsJson().value(QStringLiteral("items")).toArray().size(), 0);
    QVERIFY(model.setSelectedText(QStringLiteral("Texto alterado")));
    QVERIFY(model.isDirty());
    QVERIFY(model.hasPendingOperations());
    QVERIFY(model.hasPendingImportedTextEdits());
    QCOMPARE(model.pagesWithPendingImportedTextEdits(), QList<int>({2}));

    const QJsonArray editOperations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(editOperations.size(), 1);
    const QJsonObject editOperation = editOperations.at(0).toObject();
    QCOMPARE(editOperation.value(QStringLiteral("type")).toString(), QStringLiteral("editOriginalText"));
    QCOMPARE(editOperation.value(QStringLiteral("page")).toInt(), 2);
    QCOMPARE(editOperation.value(QStringLiteral("sourceOperationIndex")).toInt(), 7);
    QCOMPARE(editOperation.value(QStringLiteral("streamOperationIndex")).toInt(), 7);
    QCOMPARE(editOperation.value(QStringLiteral("textOperator")).toString(), QStringLiteral("Tj"));
    QCOMPARE(editOperation.value(QStringLiteral("oldText")).toString(), QStringLiteral("Texto importado"));
    QCOMPARE(editOperation.value(QStringLiteral("text")).toString(), QStringLiteral("Texto alterado"));
    QCOMPARE(editOperation.value(QStringLiteral("fontResource")).toString(), QStringLiteral("/F1"));
    QCOMPARE(editOperation.value(QStringLiteral("fontBaseName")).toString(), QStringLiteral("Helvetica"));
    QCOMPARE(model.pendingOperationDescriptions().size(), 1);
    QVERIFY(model.pendingOperationDescriptions().first().startsWith(QStringLiteral("Página 2: editar texto original")));

    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());
    QVERIFY(model.selectItem(text.id));
    QVERIFY(model.setSelectedRect(QRectF(0.10, 0.10, 0.40, 0.12)));
    QVERIFY(model.isDirty());
    QVERIFY(model.hasPendingOperations());
    QJsonArray resizedNativeTextOperations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(resizedNativeTextOperations.size(), 2);
    QCOMPARE(resizedNativeTextOperations.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("visualOriginalObject"));
    QCOMPARE(resizedNativeTextOperations.at(0).toObject().value(QStringLiteral("action")).toString(), QStringLiteral("delete"));
    QCOMPARE(resizedNativeTextOperations.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(resizedNativeTextOperations.at(1).toObject().value(QStringLiteral("text")).toString(), QStringLiteral("Texto importado"));
    QCOMPARE(resizedNativeTextOperations.at(1).toObject().value(QStringLiteral("rect")).toArray().at(2).toDouble(), 0.50);
    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());

    QVERIFY(model.selectItem(rectangleId));
    QVERIFY(!model.hasEditableOverlaySelection());
    QCOMPARE(model.selectedEditableOverlayCount(), 0);
    QVERIFY(model.setSelectedRect(QRectF(0.25, 0.32, 0.40, 0.22)));
    QVERIFY(model.setSelectedStrokeColor(QColor(QStringLiteral("#001122"))));
    QVERIFY(model.setSelectedFillColor(QColor(QStringLiteral("#ffeeaa"))));
    QVERIFY(model.setSelectedLineWidth(4.0));
    QVERIFY(model.isDirty());
    QVERIFY(model.hasPendingOperations());
    QVERIFY(model.hasPendingImportedShapeEdits());
    QCOMPARE(model.pagesWithPendingImportedEdits(), QList<int>({2}));

    const QJsonArray shapeOperations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(shapeOperations.size(), 1);
    const QJsonObject shapeOperation = shapeOperations.at(0).toObject();
    QCOMPARE(shapeOperation.value(QStringLiteral("type")).toString(), QStringLiteral("editOriginalShape"));
    QCOMPARE(shapeOperation.value(QStringLiteral("page")).toInt(), 2);
    QCOMPARE(shapeOperation.value(QStringLiteral("shape")).toString(), QStringLiteral("rectangle"));
    QCOMPARE(shapeOperation.value(QStringLiteral("shapeEditKind")).toString(), QStringLiteral("rectangleRe"));
    QCOMPARE(shapeOperation.value(QStringLiteral("sourceOperationIndex")).toInt(), 12);
    QCOMPARE(shapeOperation.value(QStringLiteral("paintOperationIndex")).toInt(), 13);
    QCOMPARE(shapeOperation.value(QStringLiteral("paintOperator")).toString(), QStringLiteral("B"));
    QCOMPARE(shapeOperation.value(QStringLiteral("pathOperationIndexes")).toArray().first().toInt(), 12);
    QCOMPARE(shapeOperation.value(QStringLiteral("strokeColor")).toString(), QStringLiteral("#001122"));
    QCOMPARE(shapeOperation.value(QStringLiteral("fillColor")).toString(), QStringLiteral("#ffeeaa"));
    QCOMPARE(shapeOperation.value(QStringLiteral("lineWidth")).toDouble(), 4.0);
    QVERIFY(model.pendingOperationDescriptions().first().startsWith(QStringLiteral("Página 2: editar forma original")));

    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());
    QVERIFY(!model.hasPendingOperations());
    QCOMPARE(model.itemById(rectangleId)->normalizedRect(), QRectF(0.20, 0.30, 0.35, 0.18));
    QCOMPARE(model.itemById(rectangleId)->strokeColor, QColor(QStringLiteral("#445566")));
    QCOMPARE(model.itemById(rectangleId)->fillColor, QColor(QStringLiteral("#ddeeff")));
    QCOMPARE(model.itemById(rectangleId)->lineWidth, 2.5);
    QCOMPARE(model.operationsJson().value(QStringLiteral("operations")).toArray().size(), 0);

    const QList<PdfEditItem> itemsAfterReset = model.itemsForPage(2);
    const PdfEditItem &readonlyText = itemsAfterReset.at(4);
    QVERIFY(readonlyText.isImported());
    QVERIFY(!readonlyText.isEditableImportedText());
    QVERIFY(readonlyText.canEditText());
    QVERIFY(readonlyText.canResize());
    QVERIFY(readonlyText.canMove());
    QVERIFY(readonlyText.canDelete());
    QCOMPARE(readonlyText.editWarning, QStringLiteral("text font is not a simple Base14 Type1 font"));
    QVERIFY(model.selectItem(readonlyText.id));
    QVERIFY(model.setSelectedText(QStringLiteral("nao altera")));
    QVERIFY(model.isDirty());
    QJsonArray visualEditOperations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(visualEditOperations.size(), 2);
    QCOMPARE(visualEditOperations.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("visualOriginalObject"));
    QCOMPARE(visualEditOperations.at(0).toObject().value(QStringLiteral("action")).toString(), QStringLiteral("delete"));
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("text")).toString(), QStringLiteral("nao altera"));
    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());
    QVERIFY(model.selectItem(readonlyText.id));
    QVERIFY(model.setSelectedFont(QStringLiteral("Times"), QString(), 700, false, false, false, 13.0));
    QVERIFY(model.setSelectedStrokeColor(QColor(QStringLiteral("#112233"))));
    visualEditOperations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(visualEditOperations.size(), 2);
    QCOMPARE(visualEditOperations.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("visualOriginalObject"));
    QCOMPARE(visualEditOperations.at(0).toObject().value(QStringLiteral("action")).toString(), QStringLiteral("delete"));
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("font")).toString(), QStringLiteral("Times"));
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("fontWeight")).toInt(), 700);
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("color")).toString(), QStringLiteral("#112233"));
    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());
    QVERIFY(model.selectItem(readonlyText.id));
    QVERIFY(model.setSelectedRect(QRectF(0.10, 0.30, 0.35, 0.12)));
    QVERIFY(model.isDirty());
    visualEditOperations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(visualEditOperations.size(), 2);
    QCOMPARE(visualEditOperations.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("visualOriginalObject"));
    QCOMPARE(visualEditOperations.at(0).toObject().value(QStringLiteral("action")).toString(), QStringLiteral("delete"));
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("text")).toString(), QStringLiteral("Texto nao editavel"));
    QCOMPARE(visualEditOperations.at(1).toObject().value(QStringLiteral("rect")).toArray().at(2).toDouble(), 0.45);
    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());
    QVERIFY(model.selectItem(readonlyText.id));
    QVERIFY(model.moveSelectedToPage(2, QRectF(0.20, 0.90, 0.25, 0.06)));
    QVERIFY(model.isDirty());
    QVERIFY(model.hasPendingOperations());
    // Non-Base14 single text now takes the native-move path: an
    // editOriginalText with nativeMoveOnly=true that injects a fresh Tm
    // before the original text-showing operator without re-encoding text.
    QJsonObject nativeMoveOperation = model.operationsJson().value(QStringLiteral("operations")).toArray().first().toObject();
    QCOMPARE(nativeMoveOperation.value(QStringLiteral("type")).toString(), QStringLiteral("editOriginalText"));
    QCOMPARE(nativeMoveOperation.value(QStringLiteral("nativeMoveOnly")).toBool(), true);
    QCOMPARE(nativeMoveOperation.value(QStringLiteral("sourceOperationIndex")).toInt(), 30);
    QCOMPARE(nativeMoveOperation.value(QStringLiteral("streamOperationIndex")).toInt(), 30);
    QCOMPARE(nativeMoveOperation.value(QStringLiteral("rect")).toArray().first().toDouble(), 0.20);
    QCOMPARE(nativeMoveOperation.value(QStringLiteral("oldRect")).toArray().first().toDouble(), 0.10);
    QVERIFY(!nativeMoveOperation.contains(QStringLiteral("text")));
    QVERIFY(!nativeMoveOperation.contains(QStringLiteral("oldText")));

    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());
    QVERIFY(model.selectItem(readonlyText.id));
    QVERIFY(model.removeSelected());
    QVERIFY(model.isDirty());
    QJsonObject visualDeleteOperation = model.operationsJson().value(QStringLiteral("operations")).toArray().first().toObject();
    QCOMPARE(visualDeleteOperation.value(QStringLiteral("type")).toString(), QStringLiteral("visualOriginalObject"));
    QCOMPARE(visualDeleteOperation.value(QStringLiteral("action")).toString(), QStringLiteral("delete"));
    QCOMPARE(visualDeleteOperation.value(QStringLiteral("originalType")).toString(), QStringLiteral("text"));
    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());

    PdfEditItem overlay;
    overlay.type = PdfEditItem::Type::Shape;
    overlay.page = 2;
    overlay.rect = QRectF(0.11, 0.11, 0.10, 0.05);
    const int overlayId = model.addItem(overlay);
    QVERIFY(model.hasEditableOverlays());
    QVERIFY(model.hasEditableOverlaySelection());
    QCOMPARE(model.selectedEditableOverlayCount(), 1);
    QCOMPARE(model.itemAt(2, QPointF(0.12, 0.12)), overlayId);
    model.markClean();

    QJsonObject reinspection = inspection;
    reinspection.insert(QStringLiteral("objects"), QJsonArray {objects.at(0)});
    QVERIFY(model.importObjectsFromInspection(reinspection));
    QVERIFY(!model.isDirty());
    QVERIFY(model.itemById(overlayId));
    QCOMPARE(model.itemsForPage(2).size(), 2);
    QCOMPARE(model.operationsJson().value(QStringLiteral("operations")).toArray().size(), 1);
    QCOMPARE(model.pendingOperationDescriptions().size(), 1);

    QVERIFY(model.clearEditableOverlays());
    QVERIFY(!model.isDirty());
    QVERIFY(!model.canUndo());
    QVERIFY(!model.itemById(overlayId));
    QVERIFY(!model.hasEditableOverlays());
    QVERIFY(!model.hasEditableOverlaySelection());
    QCOMPARE(model.itemsForPage(2).size(), 1);
    QCOMPARE(model.operationsJson().value(QStringLiteral("operations")).toArray().size(), 0);
    QCOMPARE(model.pendingOperationDescriptions().size(), 0);
    QVERIFY(!model.clearEditableOverlays());
}

void PdfEditModelTest::importedInspectionPreviewImageIsDecodedForVisualDragging()
{
    QImage preview(3, 2, QImage::Format_ARGB32);
    preview.fill(QColor(QStringLiteral("#336699")));
    QByteArray pngBytes;
    QBuffer buffer(&pngBytes);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(preview.save(&buffer, "PNG"));

    const QJsonObject inspection {
        {QStringLiteral("ok"), true},
        {QStringLiteral("version"), 1},
        {QStringLiteral("page"), 1},
        {QStringLiteral("objects"),
         QJsonArray {
             QJsonObject {
                 {QStringLiteral("id"), 1},
                 {QStringLiteral("type"), QStringLiteral("text")},
                 {QStringLiteral("source"), QStringLiteral("original")},
                 {QStringLiteral("sourceOperationIndex"), 3},
                 {QStringLiteral("streamOperationIndex"), 3},
                 {QStringLiteral("page"), 1},
                 {QStringLiteral("zOrder"), 0},
                 {QStringLiteral("rect"), QJsonArray {0.10, 0.10, 0.35, 0.18}},
                 {QStringLiteral("pdfRect"), QJsonArray {20.0, 246.0, 50.0, 20.0}},
                 {QStringLiteral("text"), QStringLiteral("Preview")},
                 {QStringLiteral("font"), QStringLiteral("Helvetica")},
                 {QStringLiteral("fontSize"), 12.0},
                 {QStringLiteral("previewImage"),
                  QJsonObject {
                      {QStringLiteral("format"), QStringLiteral("png")},
                      {QStringLiteral("width"), 3},
                      {QStringLiteral("height"), 2},
                      {QStringLiteral("data"), QString::fromLatin1(pngBytes.toBase64())},
                  }},
             },
         }},
    };

    PdfEditModel model;
    QVERIFY(model.importObjectsFromInspection(inspection));
    QCOMPARE(model.itemsForPage(1).size(), 1);
    const PdfEditItem imported = model.itemsForPage(1).constFirst();
    QVERIFY(!imported.previewImage.isNull());
    QCOMPARE(imported.previewImage.size(), QSize(3, 2));
}

void PdfEditModelTest::importedOriginalObjectsCanMoveAndDeleteWhenHelperCanTargetThem()
{
    PdfEditModel model;
    const QJsonObject inspection {
        {QStringLiteral("ok"), true},
        {QStringLiteral("version"), 1},
        {QStringLiteral("page"), 1},
        {QStringLiteral("objects"),
         QJsonArray {
             QJsonObject {
                 {QStringLiteral("id"), 1},
                 {QStringLiteral("type"), QStringLiteral("text")},
                 {QStringLiteral("source"), QStringLiteral("original")},
                 {QStringLiteral("sourceOperationIndex"), 3},
                 {QStringLiteral("streamOperationIndex"), 3},
                 {QStringLiteral("page"), 1},
                 {QStringLiteral("zOrder"), 0},
                 {QStringLiteral("rect"), QJsonArray {0.10, 0.10, 0.35, 0.18}},
                 {QStringLiteral("pdfRect"), QJsonArray {20.0, 246.0, 50.0, 20.0}},
                 {QStringLiteral("text"), QStringLiteral("Hello")},
                 {QStringLiteral("font"), QStringLiteral("Helvetica")},
                 {QStringLiteral("fontResource"), QStringLiteral("/F1")},
                 {QStringLiteral("fontBaseName"), QStringLiteral("Helvetica")},
                 {QStringLiteral("textOperator"), QStringLiteral("Tj")},
                 {QStringLiteral("encodedText"), QStringLiteral("Hello")},
                 {QStringLiteral("editableText"), true},
                 {QStringLiteral("fontSize"), 12.0},
             },
             QJsonObject {
                 {QStringLiteral("id"), 2},
                 {QStringLiteral("type"), QStringLiteral("image")},
                 {QStringLiteral("source"), QStringLiteral("original")},
                 {QStringLiteral("sourceOperationIndex"), 8},
                 {QStringLiteral("page"), 1},
                 {QStringLiteral("zOrder"), 1},
                 {QStringLiteral("rect"), QJsonArray {0.40, 0.40, 0.60, 0.60}},
                 {QStringLiteral("pdfRect"), QJsonArray {80.0, 120.0, 40.0, 60.0}},
                 {QStringLiteral("imageName"), QStringLiteral("/Im1")},
             },
         }},
    };

    QVERIFY(model.importObjectsFromInspection(inspection));
    const QList<PdfEditItem> imported = model.itemsForPage(1);
    const int textId = imported.at(0).id;
    const int imageId = imported.at(1).id;

    QVERIFY(model.selectItem(textId));
    QVERIFY(model.moveSelectedToPage(1, QRectF(0.20, 0.12, 0.25, 0.08)));
    QVERIFY(model.isDirty());
    QVERIFY(model.hasPendingImportedTextEdits());
    QJsonObject operation = model.operationsJson().value(QStringLiteral("operations")).toArray().first().toObject();
    QCOMPARE(operation.value(QStringLiteral("type")).toString(), QStringLiteral("editOriginalText"));
    QVERIFY(operation.value(QStringLiteral("move")).toBool(false));
    QCOMPARE(operation.value(QStringLiteral("text")).toString(), QStringLiteral("Hello"));

    QVERIFY(model.clearPendingOperations());
    QVERIFY(!model.isDirty());
    QCOMPARE(model.itemById(textId)->normalizedRect(), QRectF(0.10, 0.10, 0.25, 0.08));

    QVERIFY(model.selectItem(imageId));
    QVERIFY(model.setSelectedRect(QRectF(0.45, 0.42, 0.22, 0.20)));
    operation = model.operationsJson().value(QStringLiteral("operations")).toArray().first().toObject();
    QCOMPARE(operation.value(QStringLiteral("type")).toString(), QStringLiteral("visualOriginalObject"));
    QCOMPARE(operation.value(QStringLiteral("action")).toString(), QStringLiteral("move"));

    QVERIFY(model.clearPendingOperations());
    QVERIFY(model.removeSelected());
    QVERIFY(model.isDirty());
    QVERIFY(model.hasPendingImportedShapeEdits());
    operation = model.operationsJson().value(QStringLiteral("operations")).toArray().first().toObject();
    QCOMPARE(operation.value(QStringLiteral("type")).toString(), QStringLiteral("deleteOriginalObject"));
    QCOMPARE(operation.value(QStringLiteral("originalType")).toString(), QStringLiteral("image"));
    QCOMPARE(operation.value(QStringLiteral("imageName")).toString(), QStringLiteral("/Im1"));
    QCOMPARE(model.itemAt(1, QPointF(0.50, 0.50)), 0);

    model.markClean();
    QVERIFY(!model.itemById(imageId));
    QVERIFY(!model.isDirty());
}

void PdfEditModelTest::complexImportedShapeMoveFallsBackToVisualOriginalObject()
{
    PdfEditModel model;
    const QJsonObject inspection {
        {QStringLiteral("ok"), true},
        {QStringLiteral("version"), 1},
        {QStringLiteral("page"), 1},
        {QStringLiteral("objects"),
         QJsonArray {
             QJsonObject {
                 {QStringLiteral("id"), 1},
                 {QStringLiteral("type"), QStringLiteral("shape")},
                 {QStringLiteral("source"), QStringLiteral("original")},
                 {QStringLiteral("sourceOperationIndex"), 40},
                 {QStringLiteral("streamOperationIndex"), 40},
                 {QStringLiteral("page"), 1},
                 {QStringLiteral("zOrder"), 0},
                 {QStringLiteral("rect"), QJsonArray {0.10, 0.20, 0.30, 0.40}},
                 {QStringLiteral("pdfRect"), QJsonArray {20.0, 120.0, 40.0, 50.0}},
                 {QStringLiteral("shape"), QStringLiteral("ellipse")},
                 {QStringLiteral("strokeColor"), QStringLiteral("#112233")},
                 {QStringLiteral("fillColor"), QStringLiteral("#aabbcc")},
                 {QStringLiteral("lineWidth"), 1.25},
                 {QStringLiteral("editableShape"), true},
                 {QStringLiteral("shapeEditKind"), QStringLiteral("ellipseBezier")},
                 {QStringLiteral("pathOperationIndexes"), QJsonArray {40, 41, 43, 44, 46}},
                 {QStringLiteral("paintOperationIndex"), 47},
                 {QStringLiteral("paintOperator"), QStringLiteral("f")},
             },
         }},
    };

    QVERIFY(model.importObjectsFromInspection(inspection));
    const int shapeId = model.itemsForPage(1).constFirst().id;
    QVERIFY(model.selectItem(shapeId));
    QVERIFY(model.moveSelectedToPage(1, QRectF(0.45, 0.25, 0.20, 0.20)));
    QVERIFY(model.isDirty());
    QVERIFY(model.hasPendingImportedShapeEdits());

    const QJsonArray operations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(operations.size(), 1);
    const QJsonObject operation = operations.first().toObject();
    QCOMPARE(operation.value(QStringLiteral("type")).toString(), QStringLiteral("visualOriginalObject"));
    QCOMPARE(operation.value(QStringLiteral("action")).toString(), QStringLiteral("move"));
    QCOMPARE(operation.value(QStringLiteral("originalType")).toString(), QStringLiteral("shape"));
    QCOMPARE(operation.value(QStringLiteral("sourceOperationIndex")).toInt(), 40);
    QCOMPARE(operation.value(QStringLiteral("oldRect")).toArray().first().toDouble(), 0.10);
    QCOMPARE(operation.value(QStringLiteral("rect")).toArray().first().toDouble(), 0.45);
}

void PdfEditModelTest::importedImageReplacementSerializesDeletionAndOverlayImage()
{
    PdfEditModel model;
    const QJsonObject inspection {
        {QStringLiteral("ok"), true},
        {QStringLiteral("version"), 1},
        {QStringLiteral("page"), 1},
        {QStringLiteral("objects"),
         QJsonArray {
             QJsonObject {
                 {QStringLiteral("id"), 1},
                 {QStringLiteral("type"), QStringLiteral("image")},
                 {QStringLiteral("source"), QStringLiteral("original")},
                 {QStringLiteral("sourceOperationIndex"), 8},
                 {QStringLiteral("streamOperationIndex"), 8},
                 {QStringLiteral("page"), 1},
                 {QStringLiteral("zOrder"), 1},
                 {QStringLiteral("rect"), QJsonArray {0.40, 0.40, 0.60, 0.60}},
                 {QStringLiteral("pdfRect"), QJsonArray {80.0, 120.0, 40.0, 60.0}},
                 {QStringLiteral("imageName"), QStringLiteral("/Im1")},
             },
         }},
    };

    QVERIFY(model.importObjectsFromInspection(inspection));
    const int importedImageId = model.itemsForPage(1).constFirst().id;
    QVERIFY(model.selectItem(importedImageId));
    QVERIFY(model.replaceSelectedImage(QStringLiteral("/tmp/replacement.png")));
    QVERIFY(model.hasPendingImportedShapeEdits());
    QVERIFY(model.hasEditableOverlays());

    const QJsonArray operations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(operations.size(), 2);

    const QJsonObject deleteOperation = operations.at(0).toObject();
    QCOMPARE(deleteOperation.value(QStringLiteral("type")).toString(), QStringLiteral("deleteOriginalObject"));
    QCOMPARE(deleteOperation.value(QStringLiteral("originalType")).toString(), QStringLiteral("image"));
    QCOMPARE(deleteOperation.value(QStringLiteral("imageName")).toString(), QStringLiteral("/Im1"));

    const QJsonObject replacementOperation = operations.at(1).toObject();
    QCOMPARE(replacementOperation.value(QStringLiteral("type")).toString(), QStringLiteral("image"));
    QCOMPARE(replacementOperation.value(QStringLiteral("path")).toString(), QStringLiteral("/tmp/replacement.png"));
    QCOMPARE(replacementOperation.value(QStringLiteral("rect")).toArray(), QJsonArray({0.40, 0.40, 0.60, 0.60}));
    QVERIFY(model.itemAt(1, QPointF(0.50, 0.50)) != importedImageId);
}

void PdfEditModelTest::importedEmbeddedSubsetTextUsesRebakeWhenGlyphSetAllowsIt()
{
    QJsonArray glyphs;
    const QString original = QStringLiteral("trapaceiro astuto");
    for (const QChar ch : original) {
        if (!glyphs.contains(ch.unicode())) {
            glyphs.append(ch.unicode());
        }
    }

    const QJsonObject inspection {
        {QStringLiteral("ok"), true},
        {QStringLiteral("version"), 1},
        {QStringLiteral("page"), 1},
        {QStringLiteral("objects"),
         QJsonArray {
             QJsonObject {
                 {QStringLiteral("id"), 1},
                 {QStringLiteral("type"), QStringLiteral("text")},
                 {QStringLiteral("source"), QStringLiteral("original")},
                 {QStringLiteral("sourceOperationIndex"), 3},
                 {QStringLiteral("streamOperationIndex"), 3},
                 {QStringLiteral("page"), 1},
                 {QStringLiteral("zOrder"), 0},
                 {QStringLiteral("rect"), QJsonArray {0.10, 0.10, 0.55, 0.18}},
                 {QStringLiteral("pdfRect"), QJsonArray {20.0, 246.0, 120.0, 20.0}},
                 {QStringLiteral("text"), original},
                 {QStringLiteral("font"), QStringLiteral("ABCDEF+DejaVuSerif")},
                 {QStringLiteral("fontResource"), QStringLiteral("/F1")},
                 {QStringLiteral("fontBaseName"), QStringLiteral("DejaVuSerif")},
                 {QStringLiteral("textOperator"), QStringLiteral("Tj")},
                 {QStringLiteral("encodedText"), original},
                 {QStringLiteral("editableText"), false},
                 {QStringLiteral("textRebakeAvailable"), true},
                 {QStringLiteral("embeddedFontPolicy"), QStringLiteral("installable")},
                 {QStringLiteral("fontFileSubtype"), QStringLiteral("TrueType")},
                 {QStringLiteral("fontFileSha256"), QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")},
                 {QStringLiteral("fontIsCidfont"), false},
                 {QStringLiteral("embeddedGlyphUnicodes"), glyphs},
                 {QStringLiteral("fontSize"), 18.0},
             },
         }},
    };

    PdfEditModel model;
    QVERIFY(model.importObjectsFromInspection(inspection));
    const int itemId = model.itemsForPage(1).constFirst().id;
    const PdfEditItem imported = model.itemsForPage(1).constFirst();
    QVERIFY(!imported.isEditableImportedText());
    QVERIFY(imported.canEditText());
    QVERIFY(imported.textRebakeAvailable);
    QCOMPARE(imported.embeddedFontPolicy, QStringLiteral("installable"));
    QCOMPARE(imported.embeddedGlyphUnicodes.size(), glyphs.size());

    QVERIFY(model.selectItem(itemId));
    QVERIFY(model.setSelectedText(QStringLiteral("astuto trapaceiro")));
    QJsonArray operations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(operations.size(), 1);
    QJsonObject operation = operations.first().toObject();
    QCOMPARE(operation.value(QStringLiteral("type")).toString(), QStringLiteral("editOriginalTextRebake"));
    QCOMPARE(operation.value(QStringLiteral("fontResource")).toString(), QStringLiteral("/F1"));
    QCOMPARE(operation.value(QStringLiteral("fontFileSha256")).toString(), QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    QCOMPARE(operation.value(QStringLiteral("text")).toString(), QStringLiteral("astuto trapaceiro"));

    QVERIFY(model.clearPendingOperations());
    QVERIFY(model.selectItem(itemId));
    QVERIFY(model.setSelectedText(QStringLiteral("trapaçeiro astuto")));
    operations = model.operationsJson().value(QStringLiteral("operations")).toArray();
    QCOMPARE(operations.size(), 1);
    operation = operations.first().toObject();
    QCOMPARE(operation.value(QStringLiteral("type")).toString(), QStringLiteral("editOriginalTextRebake"));
    QCOMPARE(operation.value(QStringLiteral("text")).toString(), QStringLiteral("trapaçeiro astuto"));
    QVERIFY(operation.value(QStringLiteral("embeddedGlyphUnicodes")).toArray().contains(QChar(QLatin1Char('t')).unicode()));
}

QTEST_MAIN(PdfEditModelTest)
#include "pdfeditmodeltest.moc"
