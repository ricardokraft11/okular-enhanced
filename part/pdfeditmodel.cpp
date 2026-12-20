/*
    SPDX-FileCopyrightText: 2026 Ricardo Kraft

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "pdfeditmodel.h"

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QTransform>

#include <algorithm>
#include <cmath>

namespace
{
double clampUnit(double value)
{
    return std::clamp(value, 0.0, 1.0);
}

QString typeName(PdfEditItem::Type type)
{
    switch (type) {
    case PdfEditItem::Type::TextBox:
        return QStringLiteral("text");
    case PdfEditItem::Type::Shape:
        return QStringLiteral("shape");
    case PdfEditItem::Type::Image:
        return QStringLiteral("image");
    case PdfEditItem::Type::Freehand:
        return QStringLiteral("freehand");
    case PdfEditItem::Type::Whiteout:
        return QStringLiteral("whiteout");
    case PdfEditItem::Type::Redaction:
        return QStringLiteral("redaction");
    }
    return QStringLiteral("shape");
}

QJsonArray rectToJson(const QRectF &rect)
{
    QJsonArray array;
    array.append(clampUnit(rect.left()));
    array.append(clampUnit(rect.top()));
    array.append(clampUnit(rect.right()));
    array.append(clampUnit(rect.bottom()));
    return array;
}

QRectF rectFromJson(const QJsonArray &array)
{
    if (array.size() != 4) {
        return QRectF(0.0, 0.0, 0.1, 0.1);
    }
    return QRectF(QPointF(array.at(0).toDouble(), array.at(1).toDouble()), QPointF(array.at(2).toDouble(), array.at(3).toDouble())).normalized();
}

QRectF pdfRectFromJson(const QJsonArray &array)
{
    if (array.size() != 4) {
        return {};
    }
    return QRectF(array.at(0).toDouble(), array.at(1).toDouble(), array.at(2).toDouble(), array.at(3).toDouble()).normalized();
}

QJsonArray pdfRectToJson(const QRectF &rect)
{
    QJsonArray array;
    array.append(rect.x());
    array.append(rect.y());
    array.append(rect.width());
    array.append(rect.height());
    return array;
}

QJsonArray intListToJson(const QList<int> &values)
{
    QJsonArray array;
    for (int value : values) {
        array.append(value);
    }
    return array;
}

QList<int> intListFromJson(const QJsonArray &array)
{
    QList<int> values;
    for (const QJsonValue &value : array) {
        values.append(value.toInt());
    }
    return values;
}

QList<QPointF> pointsFromJson(const QJsonArray &array)
{
    QList<QPointF> points;
    for (const QJsonValue &value : array) {
        const QJsonArray pair = value.toArray();
        if (pair.size() == 2) {
            points.append(QPointF(pair.at(0).toDouble(), pair.at(1).toDouble()));
        }
    }
    return points;
}

PdfEditItem::Type typeFromName(const QString &name)
{
    const QString normalized = name.trimmed().toLower();
    if (normalized == QLatin1String("text")) {
        return PdfEditItem::Type::TextBox;
    }
    if (normalized == QLatin1String("image")) {
        return PdfEditItem::Type::Image;
    }
    if (normalized == QLatin1String("freehand")) {
        return PdfEditItem::Type::Freehand;
    }
    if (normalized == QLatin1String("whiteout")) {
        return PdfEditItem::Type::Whiteout;
    }
    if (normalized == QLatin1String("redaction")) {
        return PdfEditItem::Type::Redaction;
    }
    return PdfEditItem::Type::Shape;
}

QColor colorFromJson(const QJsonObject &object, const QString &key, const QColor &fallback)
{
    if (!object.contains(key)) {
        return fallback;
    }
    const QColor color(object.value(key).toString());
    return color.isValid() ? color : fallback;
}

QColor optionalColorFromJson(const QJsonObject &object, const QString &key)
{
    if (!object.contains(key)) {
        return QColor(Qt::transparent);
    }
    return colorFromJson(object, key, QColor(Qt::transparent));
}

QString displayTypeName(PdfEditItem::Type type)
{
    if (type == PdfEditItem::Type::TextBox) {
        return QStringLiteral("texto");
    }
    return typeName(type);
}

QString displayShapeName(const QString &shape)
{
    if (shape == QLatin1String("ellipse")) {
        return QStringLiteral("elipse");
    }
    if (shape == QLatin1String("line")) {
        return QStringLiteral("linha");
    }
    return QStringLiteral("retângulo");
}

QString shortenedForPendingList(QString text)
{
    text = text.simplified();
    constexpr qsizetype maxLength = 42;
    if (text.size() > maxLength) {
        text = text.left(maxLength - 1) + QStringLiteral("…");
    }
    return text;
}

int normalizePdfEditFontWeight(int weight)
{
    if (weight <= 0) {
        return 400;
    }
    // Older Phase 1 JSON/presets used Qt 5's 1-99 weight scale. Qt 6 uses
    // OpenType-like 100-900 values, so preserve old data without making every
    // regular font look bold.
    if (weight <= 99) {
        if (weight <= 25) {
            return 300;
        }
        if (weight >= 75) {
            return 700;
        }
        return 400;
    }
    return std::clamp(weight, 100, 900);
}

bool inspectionObjectIsSupported(const QJsonObject &object)
{
    const QString type = object.value(QStringLiteral("type")).toString().trimmed().toLower();
    return type == QLatin1String("text") || type == QLatin1String("shape") || type == QLatin1String("image");
}

bool fuzzyRectEquals(const QRectF &left, const QRectF &right)
{
    constexpr double tolerance = 1e-7;
    return std::abs(left.left() - right.left()) <= tolerance && std::abs(left.top() - right.top()) <= tolerance && std::abs(left.right() - right.right()) <= tolerance
        && std::abs(left.bottom() - right.bottom()) <= tolerance;
}

bool fuzzyDoubleEquals(double left, double right)
{
    return std::abs(left - right) <= 1e-7;
}

bool colorEquals(const QColor &left, const QColor &right)
{
    return left.rgba() == right.rgba();
}

bool importedTextBoxWasResized(const PdfEditItem &item)
{
    if (!item.isImported() || item.type != PdfEditItem::Type::TextBox || !item.geometryEdited) {
        return false;
    }
    const QRectF current = item.normalizedRect();
    const QRectF original = item.originalRect.normalized();
    return !fuzzyDoubleEquals(current.width(), original.width()) || !fuzzyDoubleEquals(current.height(), original.height());
}

bool importedShapeHasChanges(const PdfEditItem &item)
{
    if (!item.isEditableImportedShape()) {
        return false;
    }
    return !fuzzyRectEquals(item.normalizedRect(), item.originalRect.normalized()) || !colorEquals(item.strokeColor, item.originalStrokeColor) || !colorEquals(item.fillColor, item.originalFillColor)
        || !fuzzyDoubleEquals(item.lineWidth, item.originalLineWidth);
}

bool importedShapeCanUseNativeStreamEdit(const PdfEditItem &item)
{
    if (!item.isEditableImportedShape() || item.sourceOperationIndex < 0 || item.paintOperationIndex < item.sourceOperationIndex || item.pathOperationIndexes.isEmpty() || item.shapeEditKind.isEmpty()) {
        return false;
    }

    QList<int> sortedPathIndexes = item.pathOperationIndexes;
    std::sort(sortedPathIndexes.begin(), sortedPathIndexes.end());
    if (sortedPathIndexes.constFirst() != item.sourceOperationIndex) {
        return false;
    }
    if (sortedPathIndexes.size() != item.paintOperationIndex - item.sourceOperationIndex) {
        return false;
    }
    for (int offset = 0; offset < sortedPathIndexes.size(); ++offset) {
        if (sortedPathIndexes.at(offset) != item.sourceOperationIndex + offset) {
            return false;
        }
    }
    return true;
}

bool importedItemHasVisualRect(const PdfEditItem &item)
{
    return item.isImported() && item.normalizedRect().isValid();
}

bool importedDeletionCanUseNativeStreamEdit(const PdfEditItem &item)
{
    if (!item.isImported() || item.sourceOperationIndex < 0) {
        return false;
    }
    if (item.type == PdfEditItem::Type::TextBox) {
        return item.isEditableImportedText();
    }
    if (item.type == PdfEditItem::Type::Shape) {
        return importedShapeCanUseNativeStreamEdit(item);
    }
    return item.type == PdfEditItem::Type::Image;
}

}

QRectF PdfEditItem::normalizedRect() const
{
    return QRectF(QPointF(clampUnit(rect.left()), clampUnit(rect.top())), QPointF(clampUnit(rect.right()), clampUnit(rect.bottom()))).normalized();
}

bool PdfEditItem::isImported() const
{
    return origin == Origin::Imported;
}

bool PdfEditItem::isEditableOverlay() const
{
    return origin == Origin::Overlay;
}

bool PdfEditItem::isEditableImportedText() const
{
    return origin == Origin::Imported && type == Type::TextBox && editableImportedText;
}

bool PdfEditItem::isEditableImportedShape() const
{
    return origin == Origin::Imported && type == Type::Shape && editableImportedShape;
}

bool PdfEditItem::canMove() const
{
    return isEditableOverlay() || importedItemHasVisualRect(*this);
}

bool PdfEditItem::canDelete() const
{
    if (isEditableOverlay()) {
        return true;
    }
    return importedItemHasVisualRect(*this);
}

bool PdfEditItem::canResize() const
{
    return isEditableOverlay() || isEditableImportedShape() || (isImported() && type == Type::Image && importedItemHasVisualRect(*this)) || (type == Type::TextBox && canEditText() && importedItemHasVisualRect(*this));
}

bool PdfEditItem::canEditText() const
{
    const bool rebakeAllowed = textRebakeAvailable && embeddedFontPolicy != QLatin1String("no_subset") && embeddedFontPolicy != QLatin1String("restricted") && !fontIsCidfont;
    const bool visualOverlayFallbackAllowed = isImported() && importedItemHasVisualRect(*this);
    return type == Type::TextBox && (isEditableOverlay() || isEditableImportedText() || rebakeAllowed || visualOverlayFallbackAllowed);
}

bool PdfEditItem::hasPendingImportedTextEdit() const
{
    return isEditableImportedText() && !textStyleEdited && !importedTextBoxWasResized(*this) && !removed && (textEdited || geometryEdited) && sourceOperationIndex >= 0;
}

bool PdfEditItem::hasPendingImportedTextRebake() const
{
    return isImported() && type == Type::TextBox && !textStyleEdited && !isEditableImportedText() && textRebakeAvailable && embeddedFontPolicy != QLatin1String("no_subset") && embeddedFontPolicy != QLatin1String("restricted") &&
        !fontIsCidfont && !removed && (textEdited || geometryEdited) && sourceOperationIndex >= 0;
}

bool PdfEditItem::hasPendingImportedVisualTextEdit() const
{
    return isImported() && type == Type::TextBox && !removed && (textEdited || importedTextBoxWasResized(*this)) && !hasPendingImportedTextEdit() && !hasPendingImportedTextRebake() && importedItemHasVisualRect(*this);
}

bool PdfEditItem::hasPendingImportedShapeEdit() const
{
    return !removed && importedShapeHasChanges(*this) && importedShapeCanUseNativeStreamEdit(*this);
}

bool PdfEditItem::hasPendingImportedDeletion() const
{
    return removed && canDelete();
}

QList<int> PdfEditItem::nativeMoveStreamIndexes() const
{
    if (type != Type::TextBox || removed || !geometryEdited) {
        return {};
    }
    if (!streamOperationIndexes.isEmpty()) {
        return streamOperationIndexes;
    }
    if (streamOperationIndex >= 0) {
        return {streamOperationIndex};
    }
    return {};
}

bool PdfEditItem::hasPendingImportedNativeMove() const
{
    if (type != Type::TextBox || removed || !geometryEdited || textEdited) {
        return false;
    }
    // Single editable Base14 text already takes the existing
    // editOriginalText (move=true) path; reserve the new native-move
    // pipeline for grouped text and for non-Base14 single text imports.
    if (editableImportedText && !groupedText) {
        return false;
    }
    if (textOperator.isEmpty()) {
        return false;
    }
    return !nativeMoveStreamIndexes().isEmpty();
}

bool PdfEditItem::hasPendingImportedVisualMove() const
{
    return importedItemHasVisualRect(*this) && !removed && geometryEdited && !textEdited && !isEditableImportedText()
        && !(isEditableImportedShape() && importedShapeCanUseNativeStreamEdit(*this)) && !hasPendingImportedNativeMove() && !hasPendingImportedTextRebake();
}

bool PdfEditItem::contains(int pageNumber, const QPointF &normalizedPoint) const
{
    return !removed && page == pageNumber && normalizedRect().adjusted(-0.006, -0.006, 0.006, 0.006).contains(normalizedPoint);
}

bool PdfEditItem::canTransformImage() const
{
    return !removed && type == Type::Image && (isEditableOverlay() || originalObject.value(QStringLiteral("imageTransformable")).toBool(false));
}

bool PdfEditItem::hasPendingImportedImageEdit() const
{
    return isImported() && canTransformImage() && imageEdited;
}

QImage PdfEditItem::transformedImagePreview() const
{
    QImage source = isImported() ? previewImage : QImage(imagePath);
    if (source.isNull()) {
        return source;
    }
    // Round both crop boundaries identically to avoid cumulative pixel drift.
    const int left = qRound(imageCrop.left() * source.width());
    const int top = qRound(imageCrop.top() * source.height());
    const int right = qRound(imageCrop.right() * source.width());
    const int bottom = qRound(imageCrop.bottom() * source.height());
    source = source.copy(QRect(left, top, qMax(1, right - left), qMax(1, bottom - top)));
    return source.transformed(QTransform().rotate(rotation));
}

QJsonObject PdfEditItem::toOperation() const
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeName(type));
    object.insert(QStringLiteral("page"), page);
    object.insert(QStringLiteral("rect"), rectToJson(normalizedRect()));
    object.insert(QStringLiteral("rotation"), rotation);
    if (viewRotation != 0) {
        object.insert(QStringLiteral("viewRotation"), viewRotation);
    }
    object.insert(QStringLiteral("opacity"), opacity);
    object.insert(QStringLiteral("zOrder"), zOrder);
    if (groupId > 0) {
        object.insert(QStringLiteral("groupId"), groupId);
    }

    switch (type) {
    case Type::TextBox:
        object.insert(QStringLiteral("text"), text);
        object.insert(QStringLiteral("font"), fontFamily);
        object.insert(QStringLiteral("fontStyle"), fontStyleName);
        object.insert(QStringLiteral("fontWeight"), fontWeight);
        object.insert(QStringLiteral("bold"), normalizePdfEditFontWeight(fontWeight) >= 600);
        object.insert(QStringLiteral("italic"), fontItalic);
        object.insert(QStringLiteral("underline"), fontUnderline);
        object.insert(QStringLiteral("strikeOut"), fontStrikeOut);
        object.insert(QStringLiteral("embedFont"), true);
        object.insert(QStringLiteral("fontSize"), fontSize);
        object.insert(QStringLiteral("color"), strokeColor.name(QColor::HexRgb));
        break;
    case Type::Shape:
        object.insert(QStringLiteral("shape"), shape);
        object.insert(QStringLiteral("strokeColor"), strokeColor.name(QColor::HexRgb));
        if (fillColor.alpha() > 0) {
            object.insert(QStringLiteral("fillColor"), fillColor.name(QColor::HexRgb));
        }
        object.insert(QStringLiteral("lineWidth"), lineWidth);
        break;
    case Type::Image:
        object.insert(QStringLiteral("path"), imagePath);
        object.insert(QStringLiteral("imageCrop"), rectToJson(imageCrop));
        break;
    case Type::Freehand: {
        QJsonArray pointArray;
        for (const QPointF &point : points) {
            QJsonArray pair;
            pair.append(clampUnit(point.x()));
            pair.append(clampUnit(point.y()));
            pointArray.append(pair);
        }
        object.insert(QStringLiteral("points"), pointArray);
        object.insert(QStringLiteral("strokeColor"), strokeColor.name(QColor::HexRgb));
        object.insert(QStringLiteral("lineWidth"), lineWidth);
        break;
    }
    case Type::Whiteout:
        object.insert(QStringLiteral("fillColor"), fillColor.alpha() == 0 ? QStringLiteral("#ffffff") : fillColor.name(QColor::HexRgb));
        break;
    case Type::Redaction:
        object.insert(QStringLiteral("fillColor"), fillColor.alpha() == 0 ? QStringLiteral("#000000") : fillColor.name(QColor::HexRgb));
        break;
    }

    return object;
}

QJsonObject PdfEditItem::toOriginalTextOperation() const
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), QStringLiteral("editOriginalText"));
    object.insert(QStringLiteral("page"), page);
    object.insert(QStringLiteral("sourceOperationIndex"), sourceOperationIndex);
    object.insert(QStringLiteral("streamOperationIndex"), streamOperationIndex >= 0 ? streamOperationIndex : sourceOperationIndex);
    object.insert(QStringLiteral("textOperator"), textOperator);
    object.insert(QStringLiteral("oldText"), originalText);
    object.insert(QStringLiteral("text"), text);
    object.insert(QStringLiteral("fontResource"), fontResource);
    object.insert(QStringLiteral("fontBaseName"), fontBaseName);
    object.insert(QStringLiteral("encodedText"), encodedText);
    if (geometryEdited) {
        object.insert(QStringLiteral("move"), true);
    }
    object.insert(QStringLiteral("rect"), rectToJson(normalizedRect()));
    object.insert(QStringLiteral("oldRect"), rectToJson(originalRect.normalized()));
    if (!pdfRect.isNull()) {
        QJsonArray pdfRectArray;
        pdfRectArray.append(pdfRect.x());
        pdfRectArray.append(pdfRect.y());
        pdfRectArray.append(pdfRect.width());
        pdfRectArray.append(pdfRect.height());
        object.insert(QStringLiteral("pdfRect"), pdfRectArray);
    }
    if (!originalPdfRect.isNull()) {
        object.insert(QStringLiteral("oldPdfRect"), pdfRectToJson(originalPdfRect));
    }
    if (originalObject.contains(QStringLiteral("textMatrix"))) {
        object.insert(QStringLiteral("textMatrix"), originalObject.value(QStringLiteral("textMatrix")).toArray());
    }
    if (originalObject.contains(QStringLiteral("textCtm"))) {
        object.insert(QStringLiteral("textCtm"), originalObject.value(QStringLiteral("textCtm")).toArray());
    }
    object.insert(QStringLiteral("zOrder"), zOrder);
    return object;
}

QJsonObject PdfEditItem::toOriginalTextRebakeOperation() const
{
    QJsonObject object = toOriginalTextOperation();
    object.insert(QStringLiteral("type"), QStringLiteral("editOriginalTextRebake"));
    object.insert(QStringLiteral("fontFileSha256"), fontFileSha256);
    object.insert(QStringLiteral("embeddedFontPolicy"), embeddedFontPolicy);
    object.insert(QStringLiteral("fontFileSubtype"), embeddedFontFileSubtype);
    object.insert(QStringLiteral("fontIsCidfont"), fontIsCidfont);
    object.insert(QStringLiteral("embeddedGlyphUnicodes"), intListToJson(embeddedGlyphUnicodes));
    return object;
}

QJsonObject PdfEditItem::toOriginalShapeOperation() const
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), QStringLiteral("editOriginalShape"));
    object.insert(QStringLiteral("page"), page);
    object.insert(QStringLiteral("shape"), shape);
    object.insert(QStringLiteral("shapeEditKind"), shapeEditKind);
    object.insert(QStringLiteral("sourceOperationIndex"), sourceOperationIndex);
    object.insert(QStringLiteral("streamOperationIndex"), streamOperationIndex >= 0 ? streamOperationIndex : sourceOperationIndex);
    object.insert(QStringLiteral("pathOperationIndexes"), intListToJson(pathOperationIndexes));
    object.insert(QStringLiteral("paintOperationIndex"), paintOperationIndex);
    object.insert(QStringLiteral("paintOperator"), paintOperator);
    object.insert(QStringLiteral("rect"), rectToJson(normalizedRect()));
    object.insert(QStringLiteral("oldRect"), rectToJson(originalRect.normalized()));
    if (!originalPdfRect.isNull()) {
        object.insert(QStringLiteral("oldPdfRect"), pdfRectToJson(originalPdfRect));
    } else if (!pdfRect.isNull()) {
        object.insert(QStringLiteral("oldPdfRect"), pdfRectToJson(pdfRect));
    }
    if (originalObject.contains(QStringLiteral("shapeCtm"))) {
        object.insert(QStringLiteral("shapeCtm"), originalObject.value(QStringLiteral("shapeCtm")).toArray());
    }
    if (strokeColor.alpha() > 0) {
        object.insert(QStringLiteral("strokeColor"), strokeColor.name(QColor::HexRgb));
    }
    if (fillColor.alpha() > 0) {
        object.insert(QStringLiteral("fillColor"), fillColor.name(QColor::HexRgb));
    }
    object.insert(QStringLiteral("lineWidth"), lineWidth);
    if (originalStrokeColor.alpha() > 0) {
        object.insert(QStringLiteral("oldStrokeColor"), originalStrokeColor.name(QColor::HexRgb));
    }
    if (originalFillColor.alpha() > 0) {
        object.insert(QStringLiteral("oldFillColor"), originalFillColor.name(QColor::HexRgb));
    }
    object.insert(QStringLiteral("oldLineWidth"), originalLineWidth);
    object.insert(QStringLiteral("zOrder"), zOrder);
    return object;
}

QJsonObject PdfEditItem::toOriginalDeleteOperation() const
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), QStringLiteral("deleteOriginalObject"));
    object.insert(QStringLiteral("page"), page);
    object.insert(QStringLiteral("originalType"), typeName(type));
    object.insert(QStringLiteral("sourceOperationIndex"), sourceOperationIndex);
    object.insert(QStringLiteral("streamOperationIndex"), streamOperationIndex >= 0 ? streamOperationIndex : sourceOperationIndex);
    object.insert(QStringLiteral("rect"), rectToJson(normalizedRect()));
    object.insert(QStringLiteral("oldRect"), rectToJson(originalRect.normalized()));
    if (!originalPdfRect.isNull()) {
        object.insert(QStringLiteral("oldPdfRect"), pdfRectToJson(originalPdfRect));
    } else if (!pdfRect.isNull()) {
        object.insert(QStringLiteral("oldPdfRect"), pdfRectToJson(pdfRect));
    }
    if (type == Type::TextBox) {
        object.insert(QStringLiteral("textOperator"), textOperator);
        object.insert(QStringLiteral("oldText"), originalText);
        object.insert(QStringLiteral("fontResource"), fontResource);
        object.insert(QStringLiteral("fontBaseName"), fontBaseName);
    } else if (type == Type::Shape) {
        object.insert(QStringLiteral("shape"), shape);
        object.insert(QStringLiteral("shapeEditKind"), shapeEditKind);
        object.insert(QStringLiteral("pathOperationIndexes"), intListToJson(pathOperationIndexes));
        object.insert(QStringLiteral("paintOperationIndex"), paintOperationIndex);
        object.insert(QStringLiteral("paintOperator"), paintOperator);
    } else if (type == Type::Image) {
        object.insert(QStringLiteral("imageName"), imagePath);
    }
    object.insert(QStringLiteral("zOrder"), zOrder);
    return object;
}

QJsonObject PdfEditItem::toOriginalVisualOperation(const QString &action) const
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), QStringLiteral("visualOriginalObject"));
    object.insert(QStringLiteral("action"), action);
    object.insert(QStringLiteral("page"), page);
    object.insert(QStringLiteral("originalType"), typeName(type));
    object.insert(QStringLiteral("sourceOperationIndex"), sourceOperationIndex);
    object.insert(QStringLiteral("streamOperationIndex"), streamOperationIndex >= 0 ? streamOperationIndex : sourceOperationIndex);
    object.insert(QStringLiteral("oldRect"), rectToJson(originalRect.normalized()));
    object.insert(QStringLiteral("rect"), rectToJson(normalizedRect()));
    if (!originalPdfRect.isNull()) {
        object.insert(QStringLiteral("oldPdfRect"), pdfRectToJson(originalPdfRect));
    } else if (!pdfRect.isNull()) {
        object.insert(QStringLiteral("oldPdfRect"), pdfRectToJson(pdfRect));
    }
    object.insert(QStringLiteral("zOrder"), zOrder);
    return object;
}

PdfEditItem PdfEditItem::fromOperation(const QJsonObject &operation)
{
    PdfEditItem item;
    item.type = typeFromName(operation.value(QStringLiteral("type")).toString(QStringLiteral("shape")));
    item.page = qMax(1, operation.value(QStringLiteral("page")).toInt(1));
    item.rect = rectFromJson(operation.value(QStringLiteral("rect")).toArray());
    item.rotation = operation.value(QStringLiteral("rotation")).toDouble(0.0);
    item.viewRotation = operation.value(QStringLiteral("viewRotation")).toInt(0);
    item.opacity = operation.value(QStringLiteral("opacity")).toDouble(1.0);
    item.zOrder = operation.value(QStringLiteral("zOrder")).toInt(0);
    item.groupId = qMax(0, operation.value(QStringLiteral("groupId")).toInt(0));

    switch (item.type) {
    case Type::TextBox:
        item.text = operation.value(QStringLiteral("text")).toString();
        item.fontFamily = operation.value(QStringLiteral("font")).toString(QStringLiteral("Helvetica"));
        item.fontStyleName = operation.value(QStringLiteral("fontStyle")).toString();
        item.fontWeight = normalizePdfEditFontWeight(operation.value(QStringLiteral("fontWeight")).toInt(operation.value(QStringLiteral("bold")).toBool(false) ? 700 : 400));
        item.fontItalic = operation.value(QStringLiteral("italic")).toBool(false);
        item.fontUnderline = operation.value(QStringLiteral("underline")).toBool(false);
        item.fontStrikeOut = operation.value(QStringLiteral("strikeOut")).toBool(false);
        item.fontSize = operation.value(QStringLiteral("fontSize")).toDouble(14.0);
        item.strokeColor = colorFromJson(operation, QStringLiteral("color"), QColor(Qt::black));
        break;
    case Type::Shape:
        item.shape = operation.value(QStringLiteral("shape")).toString(QStringLiteral("rectangle"));
        item.strokeColor = colorFromJson(operation, QStringLiteral("strokeColor"), QColor(Qt::black));
        item.fillColor = colorFromJson(operation, QStringLiteral("fillColor"), QColor(Qt::transparent));
        item.lineWidth = operation.value(QStringLiteral("lineWidth")).toDouble(1.5);
        break;
    case Type::Image:
        item.imagePath = operation.value(QStringLiteral("path")).toString();
        if (operation.contains(QStringLiteral("imageCrop"))) {
            item.imageCrop = rectFromJson(operation.value(QStringLiteral("imageCrop")).toArray());
        }
        break;
    case Type::Freehand:
        item.points = pointsFromJson(operation.value(QStringLiteral("points")).toArray());
        item.strokeColor = colorFromJson(operation, QStringLiteral("strokeColor"), QColor(Qt::black));
        item.lineWidth = operation.value(QStringLiteral("lineWidth")).toDouble(1.5);
        break;
    case Type::Whiteout:
        item.fillColor = colorFromJson(operation, QStringLiteral("fillColor"), QColor(Qt::white));
        break;
    case Type::Redaction:
        item.fillColor = colorFromJson(operation, QStringLiteral("fillColor"), QColor(Qt::black));
        break;
    }

    item.rect = item.normalizedRect();
    return item;
}

PdfEditItem PdfEditItem::fromInspectionObject(const QJsonObject &object)
{
    PdfEditItem item;
    item.origin = Origin::Imported;
    item.originalObject = object;
    item.type = typeFromName(object.value(QStringLiteral("type")).toString(QStringLiteral("shape")));
    item.page = qMax(1, object.value(QStringLiteral("page")).toInt(1));
    item.rect = rectFromJson(object.value(QStringLiteral("rect")).toArray());
    item.pdfRect = pdfRectFromJson(object.value(QStringLiteral("pdfRect")).toArray());
    item.originalRect = item.rect;
    item.originalPdfRect = item.pdfRect;
    item.zOrder = object.value(QStringLiteral("zOrder")).toInt(object.value(QStringLiteral("id")).toInt(0));
    item.sourceOperationIndex = object.value(QStringLiteral("sourceOperationIndex")).toInt(-1);
    item.streamOperationIndex = object.value(QStringLiteral("streamOperationIndex")).toInt(item.sourceOperationIndex);
    const QJsonArray streamIndexes = object.value(QStringLiteral("streamOperationIndexes")).toArray();
    if (!streamIndexes.isEmpty()) {
        for (const QJsonValue &value : streamIndexes) {
            const int index = value.toInt(-1);
            if (index >= 0) {
                item.streamOperationIndexes.append(index);
            }
        }
    } else if (item.streamOperationIndex >= 0) {
        item.streamOperationIndexes.append(item.streamOperationIndex);
    }
    item.groupedText = object.value(QStringLiteral("groupedText")).toBool(false);
    item.opacity = object.value(QStringLiteral("opacity")).toDouble(1.0);
    const QJsonObject preview = object.value(QStringLiteral("previewImage")).toObject();
    const QString previewData = preview.value(QStringLiteral("data")).toString();
    if (!previewData.isEmpty()) {
        const QByteArray imageBytes = QByteArray::fromBase64(previewData.toLatin1());
        const QByteArray format = preview.value(QStringLiteral("format")).toString(QStringLiteral("png")).toLatin1();
        item.previewImage.loadFromData(imageBytes, format.constData());
    }

    switch (item.type) {
    case Type::TextBox:
        item.text = object.value(QStringLiteral("text")).toString();
        item.originalText = item.text;
        item.editableImportedText = object.value(QStringLiteral("editableText")).toBool(false);
        item.textEdited = false;
        item.editWarning = object.value(QStringLiteral("editWarning")).toString();
        item.textOperator = object.value(QStringLiteral("textOperator")).toString();
        item.fontResource = object.value(QStringLiteral("fontResource")).toString();
        item.fontBaseName = object.value(QStringLiteral("fontBaseName")).toString();
        item.encodedText = object.value(QStringLiteral("encodedText")).toString();
        item.embeddedFontPolicy = object.value(QStringLiteral("embeddedFontPolicy")).toString();
        item.embeddedFontFileSubtype = object.value(QStringLiteral("fontFileSubtype")).toString();
        item.fontIsCidfont = object.value(QStringLiteral("fontIsCidfont")).toBool(false);
        item.fontFileSha256 = object.value(QStringLiteral("fontFileSha256")).toString();
        item.embeddedGlyphUnicodes = intListFromJson(object.value(QStringLiteral("embeddedGlyphUnicodes")).toArray());
        item.textRebakeAvailable = object.value(QStringLiteral("textRebakeAvailable")).toBool(false);
        item.fontFamily = object.value(QStringLiteral("font")).toString(QStringLiteral("Helvetica"));
        item.fontSize = object.value(QStringLiteral("fontSize")).toDouble(14.0);
        item.strokeColor = colorFromJson(object, QStringLiteral("color"), QColor(Qt::black));
        break;
    case Type::Shape:
        item.shape = object.value(QStringLiteral("shape")).toString(QStringLiteral("rectangle"));
        item.strokeColor = optionalColorFromJson(object, QStringLiteral("strokeColor"));
        item.fillColor = optionalColorFromJson(object, QStringLiteral("fillColor"));
        item.lineWidth = object.value(QStringLiteral("lineWidth")).toDouble(1.5);
        item.originalStrokeColor = item.strokeColor;
        item.originalFillColor = item.fillColor;
        item.originalLineWidth = item.lineWidth;
        item.editableImportedShape = object.value(QStringLiteral("editableShape")).toBool(false);
        item.shapeEdited = false;
        item.editWarning = object.value(QStringLiteral("editWarning")).toString();
        item.shapeEditKind = object.value(QStringLiteral("shapeEditKind")).toString();
        item.pathOperationIndexes = intListFromJson(object.value(QStringLiteral("pathOperationIndexes")).toArray());
        item.paintOperationIndex = object.value(QStringLiteral("paintOperationIndex")).toInt(-1);
        item.paintOperator = object.value(QStringLiteral("paintOperator")).toString();
        break;
    case Type::Image:
        item.imagePath = object.value(QStringLiteral("imageName")).toString();
        break;
    case Type::Freehand:
    case Type::Whiteout:
    case Type::Redaction:
        break;
    }

    item.rect = item.normalizedRect();
    return item;
}

void PdfEditModel::clear()
{
    m_items.clear();
    m_selectedId = 0;
    m_selectedIds.clear();
    m_nextId = 1;
    m_nextGroupId = 1;
    m_dirty = false;
    m_batchChangeActive = false;
    m_undoStack.clear();
    m_redoStack.clear();
}

bool PdfEditModel::isDirty() const
{
    return m_dirty;
}

bool PdfEditModel::isEmpty() const
{
    return m_items.isEmpty();
}

bool PdfEditModel::hasSelection() const
{
    for (int id : m_selectedIds) {
        if (itemById(id)) {
            return true;
        }
    }
    return m_selectedId > 0 && itemById(m_selectedId);
}

bool PdfEditModel::hasEditableOverlays() const
{
    return std::any_of(m_items.cbegin(), m_items.cend(), [](const PdfEditItem &item) {
        return item.isEditableOverlay();
    });
}

bool PdfEditModel::hasPendingImportedTextEdits() const
{
    return std::any_of(m_items.cbegin(), m_items.cend(), [](const PdfEditItem &item) {
        return item.hasPendingImportedTextEdit() || item.hasPendingImportedTextRebake() || item.hasPendingImportedVisualTextEdit() || item.hasPendingImportedNativeMove()
            || (item.type == PdfEditItem::Type::TextBox && (item.hasPendingImportedDeletion() || item.hasPendingImportedVisualMove()));
    });
}

bool PdfEditModel::hasPendingImportedShapeEdits() const
{
    return std::any_of(m_items.cbegin(), m_items.cend(), [](const PdfEditItem &item) {
        return item.hasPendingImportedImageEdit() || item.hasPendingImportedShapeEdit() || (item.type != PdfEditItem::Type::TextBox && (item.hasPendingImportedDeletion() || item.hasPendingImportedVisualMove()));
    });
}

bool PdfEditModel::hasPendingOperations() const
{
    return hasEditableOverlays() || hasPendingImportedTextEdits() || hasPendingImportedShapeEdits();
}

QList<int> PdfEditModel::pagesWithPendingImportedTextEdits() const
{
    QList<int> pages;
    for (const PdfEditItem &item : m_items) {
        if ((item.hasPendingImportedTextEdit() || item.hasPendingImportedTextRebake() || item.hasPendingImportedVisualTextEdit() || item.hasPendingImportedNativeMove()
             || (item.type == PdfEditItem::Type::TextBox && (item.hasPendingImportedDeletion() || item.hasPendingImportedVisualMove())))
            && !pages.contains(item.page)) {
            pages.append(item.page);
        }
    }
    std::sort(pages.begin(), pages.end());
    return pages;
}

QList<int> PdfEditModel::pagesWithPendingImportedEdits() const
{
    QList<int> pages;
    for (const PdfEditItem &item : m_items) {
        if ((item.hasPendingImportedTextEdit() || item.hasPendingImportedTextRebake() || item.hasPendingImportedVisualTextEdit() || item.hasPendingImportedShapeEdit() || item.hasPendingImportedDeletion() ||
             item.hasPendingImportedNativeMove() || item.hasPendingImportedImageEdit() || item.hasPendingImportedVisualMove()) &&
            !pages.contains(item.page)) {
            pages.append(item.page);
        }
    }
    std::sort(pages.begin(), pages.end());
    return pages;
}

bool PdfEditModel::hasEditableOverlaySelection() const
{
    return !selectedEditableOverlayIds().isEmpty();
}

int PdfEditModel::selectedEditableOverlayCount() const
{
    return selectedEditableOverlayIds().size();
}

const QList<PdfEditItem> &PdfEditModel::items() const
{
    return m_items;
}

QList<PdfEditItem> PdfEditModel::itemsForPage(int pageNumber) const
{
    QList<PdfEditItem> items;
    for (const PdfEditItem &item : m_items) {
        if (item.page == pageNumber) {
            items.append(item);
        }
    }
    std::sort(items.begin(), items.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        return left.zOrder < right.zOrder;
    });
    return items;
}

int PdfEditModel::selectedId() const
{
    return m_selectedId;
}

QList<int> PdfEditModel::selectedIds() const
{
    QList<int> ids;
    for (int id : m_selectedIds) {
        if (itemById(id) && !ids.contains(id)) {
            ids.append(id);
        }
    }
    if (ids.isEmpty() && itemById(m_selectedId)) {
        ids.append(m_selectedId);
    }
    return ids;
}

const PdfEditItem *PdfEditModel::selectedItem() const
{
    return itemById(m_selectedId);
}

PdfEditItem *PdfEditModel::selectedItem()
{
    return itemById(m_selectedId);
}

PdfEditItem *PdfEditModel::itemById(int id)
{
    if (id <= 0) {
        return nullptr;
    }
    for (PdfEditItem &item : m_items) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

const PdfEditItem *PdfEditModel::itemById(int id) const
{
    if (id <= 0) {
        return nullptr;
    }
    for (const PdfEditItem &item : m_items) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

int PdfEditModel::addItem(PdfEditItem item)
{
    recordChange();
    item.origin = PdfEditItem::Origin::Overlay;
    item.originalObject = {};
    item.pdfRect = {};
    item.originalRect = {};
    item.originalPdfRect = {};
    item.sourceOperationIndex = -1;
    item.streamOperationIndex = -1;
    item.originalText.clear();
    item.editableImportedText = false;
    item.textEdited = false;
    item.editableImportedShape = false;
    item.shapeEdited = false;
    item.geometryEdited = false;
    item.removed = false;
    item.editWarning.clear();
    item.textOperator.clear();
    item.fontResource.clear();
    item.fontBaseName.clear();
    item.encodedText.clear();
    item.embeddedFontPolicy.clear();
    item.embeddedFontFileSubtype.clear();
    item.fontIsCidfont = false;
    item.fontFileSha256.clear();
    item.embeddedGlyphUnicodes.clear();
    item.textRebakeAvailable = false;
    item.shapeEditKind.clear();
    item.pathOperationIndexes.clear();
    item.paintOperationIndex = -1;
    item.paintOperator.clear();
    item.id = m_nextId++;
    item.zOrder = nextZOrder();
    item.rect = clampedRect(item.rect);
    if (item.groupId >= m_nextGroupId) {
        m_nextGroupId = item.groupId + 1;
    }
    m_items.append(item);
    m_selectedId = item.id;
    m_selectedIds = QList<int> {item.id};
    return item.id;
}

bool PdfEditModel::importObjectsFromInspection(const QJsonObject &inspection)
{
    if (!inspection.value(QStringLiteral("ok")).toBool(false)) {
        return false;
    }
    const int page = inspection.value(QStringLiteral("page")).toInt(0);
    if (page < 1) {
        return false;
    }

    for (int index = m_items.size() - 1; index >= 0; --index) {
        const PdfEditItem &item = m_items.at(index);
        if (item.isImported() && item.page == page) {
            m_selectedIds.removeAll(item.id);
            if (m_selectedId == item.id) {
                m_selectedId = 0;
            }
            m_items.removeAt(index);
        }
    }

    const QJsonArray objects = inspection.value(QStringLiteral("objects")).toArray();
    for (const QJsonValue &value : objects) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject object = value.toObject();
        if (!inspectionObjectIsSupported(object)) {
            continue;
        }
        PdfEditItem item = PdfEditItem::fromInspectionObject(object);
        item.id = m_nextId++;
        item.page = page;
        item.rect = clampedRect(item.rect);
        m_items.append(item);
    }

    m_selectedIds.erase(std::remove_if(m_selectedIds.begin(), m_selectedIds.end(), [this](int id) {
                            return itemById(id) == nullptr;
                        }),
                        m_selectedIds.end());
    if (!itemById(m_selectedId)) {
        m_selectedId = m_selectedIds.isEmpty() ? 0 : m_selectedIds.constLast();
    }
    return true;
}

bool PdfEditModel::removeSelected()
{
    const QList<int> ids = selectedIds();
    const bool hasDeletable = std::any_of(ids.cbegin(), ids.cend(), [this](int id) {
        const PdfEditItem *item = itemById(id);
        return item && item->canDelete();
    });
    if (!hasDeletable) {
        return false;
    }

    recordChange();
    for (int index = m_items.size() - 1; index >= 0; --index) {
        PdfEditItem &item = m_items[index];
        if (!ids.contains(item.id) || !item.canDelete()) {
            continue;
        }
        if (item.isEditableOverlay()) {
            m_items.removeAt(index);
        } else {
            item.removed = true;
            item.textEdited = false;
            item.shapeEdited = false;
            item.geometryEdited = false;
        }
    }
    clearSelection();
    return true;
}

bool PdfEditModel::cropSelectedImage(const QRectF &visualCrop)
{
    const PdfEditItem *item = selectedItem();
    if (!item || !item->canTransformImage() || selectedIds().size() != 1 || !visualCrop.isValid() || !QRectF(0, 0, 1, 1).contains(visualCrop) || visualCrop == QRectF(0, 0, 1, 1)) {
        return false;
    }
    const int rotation = static_cast<int>(item->rotation) % 360;
    auto inverseRotate = [rotation](QPointF p) {
        if (rotation == 90)
            return QPointF(p.y(), 1 - p.x());
        if (rotation == 180)
            return QPointF(1 - p.x(), 1 - p.y());
        if (rotation == 270)
            return QPointF(1 - p.y(), p.x());
        return p;
    };
    const QRectF crop = QRectF(inverseRotate(visualCrop.topLeft()), inverseRotate(visualCrop.bottomRight())).normalized();
    const QRectF oldCrop = item->imageCrop;
    const QRectF oldRect = item->normalizedRect();
    recordChange();
    PdfEditItem *changed = selectedItem();
    changed->imageCrop = QRectF(oldCrop.x() + crop.x() * oldCrop.width(), oldCrop.y() + crop.y() * oldCrop.height(), crop.width() * oldCrop.width(), crop.height() * oldCrop.height());
    changed->rect = QRectF(oldRect.x() + visualCrop.x() * oldRect.width(), oldRect.y() + visualCrop.y() * oldRect.height(), visualCrop.width() * oldRect.width(), visualCrop.height() * oldRect.height());
    changed->imageEdited = true;
    changed->geometryEdited = true;
    return true;
}

bool PdfEditModel::rotateSelectedImage(int degrees, const QSizeF &pageSize)
{
    const PdfEditItem *item = selectedItem();
    if (!item || !item->canTransformImage() || selectedIds().size() != 1 || degrees % 90 != 0 || degrees % 360 == 0 || pageSize.width() <= 0 || pageSize.height() <= 0) {
        return false;
    }
    QRectF rect = item->normalizedRect();
    if (degrees % 180 != 0) {
        double width = rect.height() * pageSize.height() / pageSize.width();
        double height = rect.width() * pageSize.width() / pageSize.height();
        const double scale = qMax(1.0, qMax(width, height));
        width /= scale;
        height /= scale;
        rect = QRectF(rect.center() - QPointF(width / 2, height / 2), QSizeF(width, height));
        rect.moveLeft(std::clamp(rect.left(), 0.0, 1.0 - width));
        rect.moveTop(std::clamp(rect.top(), 0.0, 1.0 - height));
    }
    recordChange();
    PdfEditItem *changed = selectedItem();
    changed->rect = rect;
    changed->rotation = ((static_cast<int>(changed->rotation) + degrees) % 360 + 360) % 360;
    changed->imageEdited = true;
    changed->geometryEdited = true;
    return true;
}

bool PdfEditModel::replaceSelectedImage(const QString &imagePath)
{
    if (imagePath.isEmpty()) {
        return false;
    }

    PdfEditItem *selected = selectedItem();
    if (!selected || selected->type != PdfEditItem::Type::Image || selected->removed) {
        return false;
    }

    if (selected->isEditableOverlay()) {
        if (selected->imagePath == imagePath) {
            return false;
        }
        recordChange();
        selected = selectedItem();
        if (!selected || selected->type != PdfEditItem::Type::Image || !selected->isEditableOverlay()) {
            return false;
        }
        selected->imagePath = imagePath;
        return true;
    }

    if (!selected->canDelete()) {
        return false;
    }

    const int originalId = selected->id;
    const int page = selected->page;
    const QRectF replacementRect = selected->normalizedRect();
    const int viewRotation = selected->viewRotation;
    const double opacity = selected->opacity;
    const int groupId = selected->groupId;

    recordChange();
    selected = itemById(originalId);
    if (!selected || selected->type != PdfEditItem::Type::Image || selected->removed || selected->isEditableOverlay() || !selected->canDelete()) {
        return false;
    }

    selected->removed = true;
    selected->geometryEdited = false;
    selected->textEdited = false;
    selected->shapeEdited = false;

    PdfEditItem replacement;
    replacement.origin = PdfEditItem::Origin::Overlay;
    replacement.type = PdfEditItem::Type::Image;
    replacement.page = page;
    replacement.rect = clampedRect(replacementRect);
    replacement.viewRotation = viewRotation;
    replacement.opacity = opacity;
    replacement.groupId = groupId;
    replacement.imagePath = imagePath;
    replacement.id = m_nextId++;
    replacement.zOrder = nextZOrder();
    if (replacement.groupId >= m_nextGroupId) {
        m_nextGroupId = replacement.groupId + 1;
    }
    m_items.append(replacement);
    m_selectedId = replacement.id;
    m_selectedIds = QList<int> {replacement.id};
    return true;
}

bool PdfEditModel::duplicateSelected()
{
    const QList<int> ids = selectedEditableOverlayIds();
    if (ids.isEmpty()) {
        return false;
    }

    QList<PdfEditItem> originals;
    for (const PdfEditItem &item : m_items) {
        if (ids.contains(item.id)) {
            originals.append(item);
        }
    }
    std::sort(originals.begin(), originals.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        if (left.page == right.page) {
            return left.zOrder < right.zOrder;
        }
        return left.page < right.page;
    });

    recordChange();
    m_selectedIds.clear();
    QHash<int, int> groupIdMap;
    for (PdfEditItem duplicate : originals) {
        duplicate.origin = PdfEditItem::Origin::Overlay;
        duplicate.originalObject = {};
        duplicate.pdfRect = {};
        duplicate.originalRect = {};
        duplicate.originalPdfRect = {};
        duplicate.sourceOperationIndex = -1;
        duplicate.streamOperationIndex = -1;
        duplicate.originalText.clear();
        duplicate.editableImportedText = false;
        duplicate.textEdited = false;
        duplicate.editableImportedShape = false;
        duplicate.shapeEdited = false;
        duplicate.geometryEdited = false;
        duplicate.removed = false;
        duplicate.editWarning.clear();
        duplicate.textOperator.clear();
        duplicate.fontResource.clear();
        duplicate.fontBaseName.clear();
        duplicate.encodedText.clear();
        duplicate.embeddedFontPolicy.clear();
        duplicate.embeddedFontFileSubtype.clear();
        duplicate.fontIsCidfont = false;
        duplicate.fontFileSha256.clear();
        duplicate.embeddedGlyphUnicodes.clear();
        duplicate.textRebakeAvailable = false;
        duplicate.shapeEditKind.clear();
        duplicate.pathOperationIndexes.clear();
        duplicate.paintOperationIndex = -1;
        duplicate.paintOperator.clear();
        duplicate.previewImage = QImage();
        duplicate.id = m_nextId++;
        duplicate.zOrder = nextZOrder();
        duplicate.rect = clampedRect(duplicate.rect.translated(0.02, 0.02));
        if (duplicate.groupId > 0) {
            if (!groupIdMap.contains(duplicate.groupId)) {
                groupIdMap.insert(duplicate.groupId, m_nextGroupId++);
            }
            duplicate.groupId = groupIdMap.value(duplicate.groupId);
        }
        m_items.append(duplicate);
        m_selectedIds.append(duplicate.id);
        m_selectedId = duplicate.id;
    }
    return true;
}

bool PdfEditModel::removeItem(int id)
{
    const PdfEditItem *existing = itemById(id);
    if (!existing || !existing->isEditableOverlay()) {
        return false;
    }

    recordChange();
    for (int index = m_items.size() - 1; index >= 0; --index) {
        if (m_items.at(index).id == id) {
            m_items.removeAt(index);
            break;
        }
    }
    m_selectedIds.removeAll(id);
    if (m_selectedId == id) {
        m_selectedId = m_selectedIds.isEmpty() ? 0 : m_selectedIds.constLast();
    }
    return true;
}

bool PdfEditModel::moveSelectedBy(const QPointF &delta)
{
    const QList<int> ids = selectedMovableIds();
    if (ids.isEmpty()) {
        return false;
    }

    recordChange();
    for (int id : ids) {
        if (PdfEditItem *item = itemById(id)) {
            item->rect = clampedRect(item->rect.translated(delta));
            if (item->isImported()) {
                item->geometryEdited = item->normalizedRect() != item->originalRect.normalized();
                if (item->isEditableImportedShape()) {
                    item->shapeEdited = importedShapeHasChanges(*item);
                }
            }
        }
    }
    return true;
}

bool PdfEditModel::moveSelectedToPage(int pageNumber, const QRectF &activeRect)
{
    const QList<int> ids = selectedEditableOverlayIds();
    const PdfEditItem *active = selectedItem();
    if (!active || pageNumber < 1) {
        return false;
    }

    const QRectF clampedActiveRect = clampedRect(activeRect);
    if (ids.isEmpty()) {
        if (!active->isImported() || !active->canMove() || active->page != pageNumber) {
            return false;
        }

        recordChange();
        PdfEditItem *mutableActive = itemById(m_selectedId);
        mutableActive->rect = clampedActiveRect;
        mutableActive->geometryEdited = mutableActive->normalizedRect() != mutableActive->originalRect.normalized();
        if (mutableActive->isEditableImportedShape()) {
            mutableActive->shapeEdited = importedShapeHasChanges(*mutableActive);
        }
        return true;
    }

    if (!active->isEditableOverlay()) {
        return false;
    }

    const QPointF delta = clampedActiveRect.topLeft() - active->normalizedRect().topLeft();

    recordChange();
    for (int id : ids) {
        if (PdfEditItem *item = itemById(id)) {
            item->page = pageNumber;
            item->rect = id == m_selectedId ? clampedActiveRect : clampedRect(item->rect.translated(delta));
        }
    }
    return true;
}

bool PdfEditModel::setSelectedRect(const QRectF &rect)
{
    const PdfEditItem *selected = selectedItem();
    if (!selected || !selected->canResize()) {
        return false;
    }
    const QRectF newRect = clampedRect(rect);

    recordChange();
    PdfEditItem *mutableSelected = itemById(m_selectedId);
    mutableSelected->rect = newRect;
    if (mutableSelected->isImported()) {
        mutableSelected->geometryEdited = mutableSelected->normalizedRect() != mutableSelected->originalRect.normalized();
    }
    if (mutableSelected->isEditableImportedShape()) {
        mutableSelected->shapeEdited = importedShapeHasChanges(*mutableSelected);
    }
    return true;
}

bool PdfEditModel::setSelectedText(const QString &text)
{
    return setItemText(m_selectedId, text);
}

bool PdfEditModel::setItemText(int id, const QString &text)
{
    const PdfEditItem *item = itemById(id);
    if (!item || !item->canEditText() || text.trimmed().isEmpty()) {
        return false;
    }

    recordChange();
    PdfEditItem *mutableItem = itemById(id);
    mutableItem->text = text;
    if (mutableItem->isImported()) {
        mutableItem->textEdited = mutableItem->text != mutableItem->originalText || mutableItem->textStyleEdited;
    }
    return true;
}

bool PdfEditModel::setSelectedFont(const QString &fontFamily, const QString &fontStyleName, int fontWeight, bool italic, bool underline, bool strikeOut, double fontSize)
{
    if (fontFamily.trimmed().isEmpty() || !std::isfinite(fontSize) || fontSize <= 0)
        return false;
    const int weight = normalizePdfEditFontWeight(fontWeight);
    QList<int> changedIds;
    for (int id : selectedIds()) {
        const PdfEditItem *item = itemById(id);
        if (item && item->canEditText() && item->type == PdfEditItem::Type::TextBox &&
            (item->fontFamily != fontFamily || item->fontStyleName != fontStyleName || item->fontWeight != weight || item->fontItalic != italic || item->fontUnderline != underline || item->fontStrikeOut != strikeOut ||
             !fuzzyDoubleEquals(item->fontSize, fontSize)))
            changedIds.append(id);
    }
    if (changedIds.isEmpty())
        return false;
    recordChange();
    for (int id : changedIds) {
        PdfEditItem *item = itemById(id);
        item->fontFamily = fontFamily;
        item->fontStyleName = fontStyleName;
        item->fontWeight = weight;
        item->fontItalic = italic;
        item->fontUnderline = underline;
        item->fontStrikeOut = strikeOut;
        item->fontSize = fontSize;
        if (item->isImported()) {
            item->textEdited = true;
            item->textStyleEdited = true;
        }
    }
    return true;
}

bool PdfEditModel::setSelectedStrokeColor(const QColor &color)
{
    if (!color.isValid())
        return false;
    QList<int> changedIds;
    for (int id : selectedStyleEditableIds()) {
        const PdfEditItem *item = itemById(id);
        if (item && item->strokeColor != color)
            changedIds.append(id);
    }
    if (changedIds.isEmpty())
        return false;
    recordChange();
    for (int id : changedIds) {
        PdfEditItem *item = itemById(id);
        item->strokeColor = color;
        if (item->isImported() && item->type == PdfEditItem::Type::TextBox && item->canEditText()) {
            item->textEdited = true;
            item->textStyleEdited = true;
        }
        if (item->isEditableImportedShape())
            item->shapeEdited = importedShapeHasChanges(*item);
    }
    return true;
}

bool PdfEditModel::setSelectedFillColor(const QColor &color)
{
    const QList<int> ids = selectedStyleEditableIds();
    if (ids.isEmpty() || !color.isValid()) {
        return false;
    }

    recordChange();
    for (int id : ids) {
        if (PdfEditItem *item = itemById(id)) {
            item->fillColor = color;
            if (item->isEditableImportedShape()) {
                item->shapeEdited = importedShapeHasChanges(*item);
            }
        }
    }
    return true;
}

bool PdfEditModel::setSelectedLineWidth(double lineWidth)
{
    const QList<int> ids = selectedStyleEditableIds();
    if (ids.isEmpty() || lineWidth <= 0.0) {
        return false;
    }

    recordChange();
    for (int id : ids) {
        if (PdfEditItem *item = itemById(id)) {
            item->lineWidth = lineWidth;
            if (item->isEditableImportedShape()) {
                item->shapeEdited = importedShapeHasChanges(*item);
            }
        }
    }
    return true;
}

bool PdfEditModel::applyStyleToSelected(const PdfEditItem &styleSource)
{
    const QList<int> ids = selectedEditableOverlayIds();
    if (ids.isEmpty()) {
        return false;
    }

    recordChange();
    for (int id : ids) {
        if (PdfEditItem *item = itemById(id)) {
            if (item->type == PdfEditItem::Type::TextBox && !styleSource.fontFamily.trimmed().isEmpty() && styleSource.fontSize > 0.0) {
                item->fontFamily = styleSource.fontFamily;
                item->fontStyleName = styleSource.fontStyleName;
                item->fontWeight = styleSource.fontWeight;
                item->fontItalic = styleSource.fontItalic;
                item->fontUnderline = styleSource.fontUnderline;
                item->fontStrikeOut = styleSource.fontStrikeOut;
                item->fontSize = styleSource.fontSize;
            }
            if (styleSource.strokeColor.isValid()) {
                item->strokeColor = styleSource.strokeColor;
            }
            if (styleSource.fillColor.isValid()) {
                item->fillColor = styleSource.fillColor;
            }
            if (styleSource.lineWidth > 0.0) {
                item->lineWidth = styleSource.lineWidth;
            }
        }
    }
    return true;
}

bool PdfEditModel::bringSelectedToFront()
{
    const QList<int> ids = selectedEditableOverlayIds();
    if (ids.isEmpty()) {
        return false;
    }

    QList<PdfEditItem *> selectedItems;
    for (PdfEditItem &item : m_items) {
        if (ids.contains(item.id)) {
            selectedItems.append(&item);
        }
    }
    std::sort(selectedItems.begin(), selectedItems.end(), [](const PdfEditItem *left, const PdfEditItem *right) {
        return left->zOrder < right->zOrder;
    });

    recordChange();
    int zOrder = nextZOrder();
    for (PdfEditItem *item : selectedItems) {
        item->zOrder = zOrder++;
    }
    return true;
}

bool PdfEditModel::sendSelectedToBack()
{
    const QList<int> ids = selectedEditableOverlayIds();
    if (ids.isEmpty()) {
        return false;
    }

    QList<PdfEditItem *> selectedItems;
    for (PdfEditItem &item : m_items) {
        if (ids.contains(item.id)) {
            selectedItems.append(&item);
        }
    }
    std::sort(selectedItems.begin(), selectedItems.end(), [](const PdfEditItem *left, const PdfEditItem *right) {
        return left->zOrder < right->zOrder;
    });

    recordChange();
    int zOrder = minimumZOrder() - selectedItems.size();
    for (PdfEditItem *item : selectedItems) {
        item->zOrder = zOrder++;
    }
    return true;
}

bool PdfEditModel::groupSelected()
{
    const QList<int> ids = selectedMovableIds();
    if (ids.size() < 2) {
        return false;
    }

    recordChange();
    const int groupId = m_nextGroupId++;
    for (int id : ids) {
        if (PdfEditItem *item = itemById(id)) {
            item->groupId = groupId;
        }
    }
    return true;
}

bool PdfEditModel::ungroupSelected()
{
    const QList<int> ids = selectedMovableIds();
    if (ids.isEmpty()) {
        return false;
    }

    bool hasGroup = false;
    for (int id : ids) {
        const PdfEditItem *item = itemById(id);
        if (item && item->groupId > 0) {
            hasGroup = true;
            break;
        }
    }
    if (!hasGroup) {
        return false;
    }

    recordChange();
    for (int id : ids) {
        if (PdfEditItem *item = itemById(id)) {
            item->groupId = 0;
        }
    }
    return true;
}

bool PdfEditModel::hasSelectedGroup() const
{
    for (int id : selectedMovableIds()) {
        const PdfEditItem *item = itemById(id);
        if (item && item->groupId > 0) {
            return true;
        }
    }
    return false;
}

bool PdfEditModel::undo()
{
    if (m_undoStack.isEmpty()) {
        return false;
    }

    m_redoStack.append(captureState());
    const State state = m_undoStack.takeLast();
    restoreState(state);
    m_dirty = true;
    m_batchChangeActive = false;
    return true;
}

bool PdfEditModel::redo()
{
    if (m_redoStack.isEmpty()) {
        return false;
    }

    m_undoStack.append(captureState());
    const State state = m_redoStack.takeLast();
    restoreState(state);
    m_dirty = true;
    m_batchChangeActive = false;
    return true;
}

bool PdfEditModel::canUndo() const
{
    return !m_undoStack.isEmpty();
}

bool PdfEditModel::canRedo() const
{
    return !m_redoStack.isEmpty();
}

bool PdfEditModel::commitAppliedOperations()
{
    // Native edits invalidate content-stream indexes. Reimport from the saved
    // PDF and start a new baseline instead of replaying stale indexes against
    // the first backup on the next save.
    if (!pagesWithPendingImportedEdits().isEmpty()) {
        clear();
        return true;
    }
    markClean();
    return false;
}

void PdfEditModel::markClean()
{
    for (int index = m_items.size() - 1; index >= 0; --index) {
        const PdfEditItem &item = m_items.at(index);
        if (item.isImported() && item.removed) {
            m_selectedIds.removeAll(item.id);
            if (m_selectedId == item.id) {
                m_selectedId = 0;
            }
            m_items.removeAt(index);
        }
    }
    for (PdfEditItem &item : m_items) {
        if (item.isEditableImportedText() || item.hasPendingImportedTextRebake() || item.hasPendingImportedVisualTextEdit()) {
            item.originalText = item.text;
            item.originalRect = item.normalizedRect();
            item.textEdited = false;
            item.geometryEdited = false;
            item.encodedText = item.text;
            item.originalObject.insert(QStringLiteral("text"), item.text);
            item.originalObject.insert(QStringLiteral("encodedText"), item.encodedText);
            item.originalObject.insert(QStringLiteral("rect"), rectToJson(item.originalRect));
        }
        if (item.isEditableImportedShape()) {
            item.originalRect = item.normalizedRect();
            item.originalPdfRect = item.pdfRect;
            item.originalStrokeColor = item.strokeColor;
            item.originalFillColor = item.fillColor;
            item.originalLineWidth = item.lineWidth;
            item.shapeEdited = false;
            item.geometryEdited = false;
            item.originalObject.insert(QStringLiteral("rect"), rectToJson(item.originalRect));
            if (item.strokeColor.alpha() > 0) {
                item.originalObject.insert(QStringLiteral("strokeColor"), item.strokeColor.name(QColor::HexRgb));
            } else {
                item.originalObject.remove(QStringLiteral("strokeColor"));
            }
            if (item.fillColor.alpha() > 0) {
                item.originalObject.insert(QStringLiteral("fillColor"), item.fillColor.name(QColor::HexRgb));
            } else {
                item.originalObject.remove(QStringLiteral("fillColor"));
            }
            item.originalObject.insert(QStringLiteral("lineWidth"), item.lineWidth);
        }
        if (item.hasPendingImportedVisualMove()) {
            item.originalRect = item.normalizedRect();
            item.originalPdfRect = item.pdfRect;
            item.geometryEdited = false;
            item.originalObject.insert(QStringLiteral("rect"), rectToJson(item.originalRect));
        }
    }
    if (!itemById(m_selectedId)) {
        m_selectedId = m_selectedIds.isEmpty() ? 0 : m_selectedIds.constLast();
    }
    m_dirty = false;
    m_redoStack.clear();
}

bool PdfEditModel::clearEditableOverlays()
{
    bool removed = false;
    for (int index = m_items.size() - 1; index >= 0; --index) {
        const PdfEditItem &item = m_items.at(index);
        if (!item.isEditableOverlay()) {
            continue;
        }
        m_selectedIds.removeAll(item.id);
        if (m_selectedId == item.id) {
            m_selectedId = 0;
        }
        m_items.removeAt(index);
        removed = true;
    }
    if (!removed) {
        return false;
    }

    m_selectedIds.erase(std::remove_if(m_selectedIds.begin(), m_selectedIds.end(), [this](int id) {
                            return itemById(id) == nullptr;
                        }),
                        m_selectedIds.end());
    if (!itemById(m_selectedId)) {
        m_selectedId = m_selectedIds.isEmpty() ? 0 : m_selectedIds.constLast();
    }
    m_dirty = false;
    m_batchChangeActive = false;
    m_undoStack.clear();
    m_redoStack.clear();
    return true;
}

bool PdfEditModel::clearPendingOperations()
{
    bool changed = false;
    for (int index = m_items.size() - 1; index >= 0; --index) {
        const PdfEditItem &item = m_items.at(index);
        if (item.isEditableOverlay()) {
            m_selectedIds.removeAll(item.id);
            if (m_selectedId == item.id) {
                m_selectedId = 0;
            }
            m_items.removeAt(index);
            changed = true;
        }
    }

    for (PdfEditItem &item : m_items) {
        if (item.isImported() && item.textStyleEdited) {
            const PdfEditItem original = PdfEditItem::fromInspectionObject(item.originalObject);
            item.fontFamily = original.fontFamily;
            item.fontStyleName = original.fontStyleName;
            item.fontWeight = original.fontWeight;
            item.fontItalic = original.fontItalic;
            item.fontUnderline = original.fontUnderline;
            item.fontStrikeOut = original.fontStrikeOut;
            item.fontSize = original.fontSize;
            item.strokeColor = original.strokeColor;
            item.textStyleEdited = false;
            changed = true;
        }
        if (item.isImported() && item.imageEdited) {
            item.rect = item.originalRect;
            item.imageCrop = QRectF(0, 0, 1, 1);
            item.rotation = 0;
            item.imageEdited = false;
            item.geometryEdited = false;
            changed = true;
        }
        if (item.hasPendingImportedTextEdit() || item.hasPendingImportedTextRebake() || item.hasPendingImportedVisualTextEdit()) {
            item.text = item.originalText;
            item.rect = item.originalRect;
            item.pdfRect = item.originalPdfRect;
            item.textEdited = false;
            item.geometryEdited = false;
            changed = true;
        }
        if (item.hasPendingImportedShapeEdit()) {
            item.rect = item.originalRect;
            item.pdfRect = item.originalPdfRect;
            item.strokeColor = item.originalStrokeColor;
            item.fillColor = item.originalFillColor;
            item.lineWidth = item.originalLineWidth;
            item.shapeEdited = false;
            item.geometryEdited = false;
            changed = true;
        }
        if (item.hasPendingImportedNativeMove() || item.hasPendingImportedVisualMove()) {
            item.rect = item.originalRect;
            item.pdfRect = item.originalPdfRect;
            item.geometryEdited = false;
            changed = true;
        }
        if (item.hasPendingImportedDeletion()) {
            item.removed = false;
            changed = true;
        }
    }

    if (!changed) {
        return false;
    }

    m_selectedIds.erase(std::remove_if(m_selectedIds.begin(), m_selectedIds.end(), [this](int id) {
                            return itemById(id) == nullptr;
                        }),
                        m_selectedIds.end());
    if (!itemById(m_selectedId)) {
        m_selectedId = m_selectedIds.isEmpty() ? 0 : m_selectedIds.constLast();
    }
    m_dirty = false;
    m_batchChangeActive = false;
    m_undoStack.clear();
    m_redoStack.clear();
    return true;
}

void PdfEditModel::beginBatchChange()
{
    if (m_batchChangeActive) {
        return;
    }
    pushUndoState();
    m_redoStack.clear();
    m_batchChangeActive = true;
}

void PdfEditModel::endBatchChange()
{
    m_batchChangeActive = false;
}

PdfEditModel::State PdfEditModel::captureState() const
{
    State state;
    state.items = m_items;
    state.nextId = m_nextId;
    state.nextGroupId = m_nextGroupId;
    state.selectedId = m_selectedId;
    state.selectedIds = m_selectedIds;
    return state;
}

void PdfEditModel::restoreState(const State &state)
{
    m_items = state.items;
    m_nextId = state.nextId;
    m_nextGroupId = state.nextGroupId;
    m_selectedId = state.selectedId;
    m_selectedIds = state.selectedIds;
}

void PdfEditModel::pushUndoState()
{
    m_undoStack.append(captureState());
    if (m_undoStack.size() > 80) {
        m_undoStack.removeFirst();
    }
}

void PdfEditModel::recordChange()
{
    if (!m_batchChangeActive) {
        pushUndoState();
        m_redoStack.clear();
    }
    m_dirty = true;
}

bool PdfEditModel::selectItem(int id)
{
    if (!itemById(id)) {
        clearSelection();
        return false;
    }
    m_selectedId = id;
    m_selectedIds = QList<int> {id};
    return true;
}

bool PdfEditModel::toggleItemSelection(int id)
{
    if (!itemById(id)) {
        return false;
    }

    const int existingIndex = m_selectedIds.indexOf(id);
    if (existingIndex >= 0) {
        m_selectedIds.removeAt(existingIndex);
        if (m_selectedId == id) {
            m_selectedId = m_selectedIds.isEmpty() ? 0 : m_selectedIds.constLast();
        }
    } else {
        m_selectedIds.append(id);
        m_selectedId = id;
    }
    return true;
}

bool PdfEditModel::activateSelectedItem(int id)
{
    if (!selectedIds().contains(id)) {
        return false;
    }
    m_selectedId = id;
    if (!m_selectedIds.contains(id)) {
        m_selectedIds.append(id);
    }
    return true;
}

bool PdfEditModel::selectItemOrGroup(int id)
{
    const PdfEditItem *item = itemById(id);
    if (!item) {
        clearSelection();
        return false;
    }

    if (item->groupId <= 0) {
        return selectItem(id);
    }

    selectIds(idsForGroup(item->groupId), id);
    return true;
}

bool PdfEditModel::toggleItemOrGroupSelection(int id)
{
    const PdfEditItem *item = itemById(id);
    if (!item) {
        return false;
    }

    const QList<int> ids = item->groupId > 0 ? idsForGroup(item->groupId) : QList<int> {id};
    if (ids.isEmpty()) {
        return false;
    }

    bool allSelected = true;
    for (int itemId : ids) {
        if (!m_selectedIds.contains(itemId)) {
            allSelected = false;
            break;
        }
    }

    if (allSelected) {
        for (int itemId : ids) {
            m_selectedIds.removeAll(itemId);
        }
        if (ids.contains(m_selectedId)) {
            m_selectedId = m_selectedIds.isEmpty() ? 0 : m_selectedIds.constLast();
        }
        return true;
    }

    for (int itemId : ids) {
        if (!m_selectedIds.contains(itemId)) {
            m_selectedIds.append(itemId);
        }
    }
    m_selectedId = id;
    return true;
}

bool PdfEditModel::selectAll()
{
    if (m_items.isEmpty()) {
        clearSelection();
        return false;
    }

    QList<PdfEditItem> orderedItems = m_items;
    std::sort(orderedItems.begin(), orderedItems.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        if (left.page == right.page) {
            return left.zOrder < right.zOrder;
        }
        return left.page < right.page;
    });

    m_selectedIds.clear();
    for (const PdfEditItem &item : orderedItems) {
        if (item.isEditableOverlay()) {
            m_selectedIds.append(item.id);
        }
    }
    if (m_selectedIds.isEmpty()) {
        m_selectedId = 0;
        return false;
    }
    if (!m_selectedIds.contains(m_selectedId)) {
        m_selectedId = m_selectedIds.constLast();
    }
    return true;
}

void PdfEditModel::clearSelection()
{
    m_selectedId = 0;
    m_selectedIds.clear();
}

int PdfEditModel::itemAt(int pageNumber, const QPointF &normalizedPoint) const
{
    QList<PdfEditItem> items = itemsForPage(pageNumber);
    std::sort(items.begin(), items.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        return left.zOrder > right.zOrder;
    });
    for (const PdfEditItem &item : items) {
        if (item.isEditableOverlay() && item.contains(pageNumber, normalizedPoint)) {
            return item.id;
        }
    }
    for (const PdfEditItem &item : items) {
        if (item.isImported() && item.contains(pageNumber, normalizedPoint)) {
            return item.id;
        }
    }
    return 0;
}

QJsonObject PdfEditModel::selectedItemsJson() const
{
    QJsonArray itemArray;
    QList<PdfEditItem> selected;
    const QList<int> ids = selectedIds();
    for (const PdfEditItem &item : m_items) {
        if (ids.contains(item.id) && item.isEditableOverlay()) {
            selected.append(item);
        }
    }
    std::sort(selected.begin(), selected.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        if (left.page == right.page) {
            return left.zOrder < right.zOrder;
        }
        return left.page < right.page;
    });
    for (const PdfEditItem &item : selected) {
        itemArray.append(item.toOperation());
    }

    QJsonObject object;
    object.insert(QStringLiteral("version"), 1);
    object.insert(QStringLiteral("source"), QStringLiteral("okular-pdf-edit-overlay-clipboard"));
    object.insert(QStringLiteral("items"), itemArray);
    return object;
}

bool PdfEditModel::pasteItemsFromJson(const QJsonObject &payload, int targetPage, const QPointF &targetTopLeft)
{
    if (targetPage < 1) {
        return false;
    }
    const QJsonArray itemArray = payload.value(QStringLiteral("items")).toArray();
    if (itemArray.isEmpty()) {
        return false;
    }

    QList<PdfEditItem> pastedItems;
    QRectF sourceBounds;
    bool haveBounds = false;
    for (const QJsonValue &value : itemArray) {
        if (!value.isObject()) {
            continue;
        }
        PdfEditItem item = PdfEditItem::fromOperation(value.toObject());
        const QRectF rect = item.normalizedRect();
        sourceBounds = haveBounds ? sourceBounds.united(rect) : rect;
        haveBounds = true;
        pastedItems.append(item);
    }
    if (pastedItems.isEmpty() || !haveBounds) {
        return false;
    }

    const QPointF delta = targetTopLeft - sourceBounds.topLeft();
    QHash<int, int> groupIdMap;

    recordChange();
    m_selectedIds.clear();
    for (PdfEditItem item : pastedItems) {
        item.origin = PdfEditItem::Origin::Overlay;
        item.originalObject = {};
        item.pdfRect = {};
        item.originalRect = {};
        item.originalPdfRect = {};
        item.sourceOperationIndex = -1;
        item.streamOperationIndex = -1;
        item.originalText.clear();
        item.editableImportedText = false;
        item.textEdited = false;
        item.editableImportedShape = false;
        item.shapeEdited = false;
        item.geometryEdited = false;
        item.removed = false;
        item.editWarning.clear();
        item.textOperator.clear();
        item.fontResource.clear();
        item.fontBaseName.clear();
        item.encodedText.clear();
        item.embeddedFontPolicy.clear();
        item.embeddedFontFileSubtype.clear();
        item.fontIsCidfont = false;
        item.fontFileSha256.clear();
        item.embeddedGlyphUnicodes.clear();
        item.textRebakeAvailable = false;
        item.shapeEditKind.clear();
        item.pathOperationIndexes.clear();
        item.paintOperationIndex = -1;
        item.paintOperator.clear();
        item.id = m_nextId++;
        item.page = targetPage;
        item.zOrder = nextZOrder();
        item.rect = clampedRect(item.normalizedRect().translated(delta));
        if (item.groupId > 0) {
            if (!groupIdMap.contains(item.groupId)) {
                groupIdMap.insert(item.groupId, m_nextGroupId++);
            }
            item.groupId = groupIdMap.value(item.groupId);
        }
        m_items.append(item);
        m_selectedIds.append(item.id);
        m_selectedId = item.id;
    }
    return true;
}

QStringList PdfEditModel::pendingOperationDescriptions() const
{
    QStringList descriptions;
    QList<PdfEditItem> items = m_items;
    std::sort(items.begin(), items.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        if (left.page == right.page) {
            return left.zOrder < right.zOrder;
        }
        return left.page < right.page;
    });

    for (const PdfEditItem &item : items) {
        if (item.hasPendingImportedDeletion()) {
            descriptions.append(QStringLiteral("Página %1: excluir objeto original — %2").arg(item.page).arg(displayTypeName(item.type)));
            continue;
        }
        if (item.hasPendingImportedTextEdit()) {
            descriptions.append(QStringLiteral("Página %1: editar texto original — %2").arg(item.page).arg(item.geometryEdited && !item.textEdited ? QStringLiteral("mover") : shortenedForPendingList(item.text)));
            continue;
        }
        if (item.hasPendingImportedTextRebake()) {
            descriptions.append(QStringLiteral("Página %1: reembutir texto original — %2").arg(item.page).arg(shortenedForPendingList(item.text)));
            continue;
        }
        if (item.hasPendingImportedVisualTextEdit()) {
            descriptions.append(QStringLiteral("Página %1: converter texto original para overlay — %2").arg(item.page).arg(shortenedForPendingList(item.text)));
            continue;
        }
        if (item.hasPendingImportedImageEdit()) {
            descriptions.append(QStringLiteral("Página %1: recortar/girar imagem original").arg(item.page));
            continue;
        }
        if (item.hasPendingImportedShapeEdit()) {
            descriptions.append(QStringLiteral("Página %1: editar forma original — %2").arg(item.page).arg(displayShapeName(item.shape)));
            continue;
        }
        if (item.hasPendingImportedNativeMove()) {
            const int count = item.nativeMoveStreamIndexes().size();
            descriptions.append(QStringLiteral("Página %1: mover texto original (%2 op) — preserva texto selecionável").arg(item.page).arg(count));
            continue;
        }
        if (item.hasPendingImportedVisualMove()) {
            descriptions.append(QStringLiteral("Página %1: mover objeto original — %2").arg(item.page).arg(displayTypeName(item.type)));
            continue;
        }
        if (item.isEditableOverlay()) {
            QString description = QStringLiteral("Página %1: %2").arg(item.page).arg(displayTypeName(item.type));
            if (item.type == PdfEditItem::Type::TextBox && !item.text.trimmed().isEmpty()) {
                description += QStringLiteral(" — ") + shortenedForPendingList(item.text);
            }
            descriptions.append(description);
        }
    }
    return descriptions;
}

QJsonObject PdfEditModel::operationsJson() const
{
    QJsonArray operations;
    QList<PdfEditItem> items = m_items;
    std::sort(items.begin(), items.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        if (left.page == right.page) {
            return left.zOrder < right.zOrder;
        }
        return left.page < right.page;
    });
    for (const PdfEditItem &item : items) {
        if (item.hasPendingImportedDeletion()) {
            operations.append(importedDeletionCanUseNativeStreamEdit(item) ? item.toOriginalDeleteOperation() : item.toOriginalVisualOperation(QStringLiteral("delete")));
        } else if (item.isEditableOverlay()) {
            operations.append(item.toOperation());
        } else if (item.hasPendingImportedTextEdit()) {
            operations.append(item.toOriginalTextOperation());
        } else if (item.hasPendingImportedTextRebake()) {
            operations.append(item.toOriginalTextRebakeOperation());
        } else if (item.hasPendingImportedVisualTextEdit()) {
            operations.append(item.originalObject.value(QStringLiteral("replaceTextStyleNatively")).toBool(false) ? item.toOriginalDeleteOperation() : item.toOriginalVisualOperation(QStringLiteral("delete")));
            operations.append(item.toOperation());
        } else if (item.hasPendingImportedImageEdit()) {
            QJsonObject operation = item.toOperation();
            operation.insert(QStringLiteral("type"), QStringLiteral("editOriginalImage"));
            operation.insert(QStringLiteral("imageName"), item.imagePath);
            operation.insert(QStringLiteral("streamOperationIndex"), item.streamOperationIndex >= 0 ? item.streamOperationIndex : item.sourceOperationIndex);
            operation.insert(QStringLiteral("oldRect"), rectToJson(item.originalRect));
            operations.append(operation);
        } else if (item.hasPendingImportedShapeEdit()) {
            operations.append(item.toOriginalShapeOperation());
        } else if (item.hasPendingImportedNativeMove()) {
            // Emit one native-move text op per stream operation index covered
            // by the item. The helper inserts a fresh `Tm` before each
            // text-showing operator without re-encoding the text bytes, so
            // grouped/non-Base14 imports keep selectable, searchable text
            // after the move.
            const QList<int> indexes = item.nativeMoveStreamIndexes();
            for (const int idx : indexes) {
                QJsonObject op = item.toOriginalTextOperation();
                op.insert(QStringLiteral("nativeMoveOnly"), true);
                op.insert(QStringLiteral("sourceOperationIndex"), idx);
                op.insert(QStringLiteral("streamOperationIndex"), idx);
                op.remove(QStringLiteral("oldText"));
                op.remove(QStringLiteral("text"));
                op.remove(QStringLiteral("encodedText"));
                op.remove(QStringLiteral("textOperator"));
                op.remove(QStringLiteral("fontResource"));
                op.remove(QStringLiteral("fontBaseName"));
                operations.append(op);
            }
        } else if (item.hasPendingImportedVisualMove()) {
            operations.append(item.toOriginalVisualOperation(QStringLiteral("move")));
        }
    }

    QJsonObject object;
    object.insert(QStringLiteral("version"), 1);
    object.insert(QStringLiteral("operations"), operations);
    return object;
}

int PdfEditModel::nextZOrder() const
{
    int zOrder = 0;
    for (const PdfEditItem &item : m_items) {
        zOrder = qMax(zOrder, item.zOrder + 1);
    }
    return zOrder;
}

int PdfEditModel::minimumZOrder() const
{
    int zOrder = 0;
    for (const PdfEditItem &item : m_items) {
        zOrder = qMin(zOrder, item.zOrder);
    }
    return zOrder;
}

QList<int> PdfEditModel::idsForGroup(int groupId) const
{
    QList<PdfEditItem> items;
    for (const PdfEditItem &item : m_items) {
        if (groupId > 0 && item.groupId == groupId) {
            items.append(item);
        }
    }
    std::sort(items.begin(), items.end(), [](const PdfEditItem &left, const PdfEditItem &right) {
        if (left.page == right.page) {
            return left.zOrder < right.zOrder;
        }
        return left.page < right.page;
    });

    QList<int> ids;
    for (const PdfEditItem &item : items) {
        ids.append(item.id);
    }
    return ids;
}

QList<int> PdfEditModel::selectedEditableOverlayIds() const
{
    QList<int> ids;
    for (int id : selectedIds()) {
        const PdfEditItem *item = itemById(id);
        if (item && item->isEditableOverlay()) {
            ids.append(id);
        }
    }
    return ids;
}

QList<int> PdfEditModel::selectedMovableIds() const
{
    QList<int> ids;
    for (int id : selectedIds()) {
        const PdfEditItem *item = itemById(id);
        if (item && !item->removed && item->canMove()) {
            ids.append(id);
        }
    }
    return ids;
}

QList<int> PdfEditModel::selectedStyleEditableIds() const
{
    QList<int> ids;
    for (int id : selectedIds()) {
        const PdfEditItem *item = itemById(id);
        if (item && (item->isEditableOverlay() || item->isEditableImportedShape() || (item->type == PdfEditItem::Type::TextBox && item->canEditText()))) {
            ids.append(id);
        }
    }
    return ids;
}

void PdfEditModel::selectIds(const QList<int> &ids, int activeId)
{
    m_selectedIds.clear();
    for (int id : ids) {
        if (itemById(id) && !m_selectedIds.contains(id)) {
            m_selectedIds.append(id);
        }
    }
    m_selectedId = m_selectedIds.contains(activeId) ? activeId : (m_selectedIds.isEmpty() ? 0 : m_selectedIds.constLast());
}

QRectF PdfEditModel::clampedRect(const QRectF &rect)
{
    QRectF normalized = rect.normalized();
    const double width = qBound(0.01, normalized.width(), 1.0);
    const double height = qBound(0.01, normalized.height(), 1.0);
    double left = normalized.left();
    double top = normalized.top();
    if (left < 0.0) {
        left = 0.0;
    }
    if (top < 0.0) {
        top = 0.0;
    }
    if (left + width > 1.0) {
        left = 1.0 - width;
    }
    if (top + height > 1.0) {
        top = 1.0 - height;
    }
    return QRectF(left, top, width, height);
}
