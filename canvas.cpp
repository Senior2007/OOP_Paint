#include "canvas.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>

#include <algorithm>

namespace {

QColor selectionColor() {
    return QColor(32, 106, 226);
}

bool shouldSkipShape(const Shape& shape) {
    const QRectF bounds = shapeBounds(shape);
    return bounds.width() < 2.0 && bounds.height() < 2.0;
}

} // namespace

Canvas::Canvas(ShapeRegistry* registry, QWidget* parent)
    : QWidget(parent),
      m_registry(registry) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    initializeDocument();
}

const QVector<LayerData>& Canvas::layers() const {
    return m_document.layers;
}

QString Canvas::activeLayerId() const {
    return m_document.activeLayerId;
}

int Canvas::selectedCount() const {
    return m_document.selectedIds.size();
}

const Shape* Canvas::primarySelectedShape() const {
    for (auto layerIt = m_document.layers.crbegin(); layerIt != m_document.layers.crend(); ++layerIt) {
        for (auto shapeIt = layerIt->shapes.crbegin(); shapeIt != layerIt->shapes.crend(); ++shapeIt) {
            if (m_document.selectedIds.contains(shapeIt->id)) {
                return &(*shapeIt);
            }
        }
    }
    return nullptr;
}

ShapeStyle Canvas::currentStyle() const {
    return m_currentStyle;
}

QString Canvas::currentToolId() const {
    return m_currentToolId;
}

bool Canvas::canUndo() const {
    return !m_undoStack.isEmpty();
}

bool Canvas::canRedo() const {
    return !m_redoStack.isEmpty();
}

bool Canvas::saveToFile(const QString& filePath, QString* errorMessage) const {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }

    const QJsonDocument document(serializeDocument());
    const qint64 written = file.write(document.toJson(QJsonDocument::Indented));
    if (written < 0) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }
    return true;
}

bool Canvas::loadFromFile(const QString& filePath, QStringList* skippedTypes, QString* errorMessage) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (errorMessage) {
            *errorMessage = parseError.error == QJsonParseError::NoError
                ? QStringLiteral("Файл не содержит корректный JSON-объект.")
                : parseError.errorString();
        }
        return false;
    }

    DocumentState before = m_document;
    QStringList localSkipped;
    if (!deserializeDocument(document.object(), &localSkipped, errorMessage)) {
        return false;
    }

    if (skippedTypes) {
        *skippedTypes = localSkipped;
    }

    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
    return true;
}

void Canvas::setSelectMode() {
    if (m_currentToolId.isEmpty()) {
        return;
    }
    cancelDraft();
    m_currentToolId.clear();
    emit activeToolChanged(m_currentToolId);
    update();
}

void Canvas::setTool(const QString& typeId) {
    if (typeId.isEmpty()) {
        setSelectMode();
        return;
    }

    if (!m_registry || !m_registry->definition(typeId)) {
        return;
    }

    if (m_currentToolId == typeId) {
        return;
    }

    cancelDraft();
    m_currentToolId = typeId;
    emit activeToolChanged(m_currentToolId);
    update();
}

void Canvas::setStrokeColor(const QColor& color) {
    if (!color.isValid()) {
        return;
    }

    if (m_document.selectedIds.isEmpty()) {
        if (m_currentStyle.strokeColor == color) {
            return;
        }
        m_currentStyle.strokeColor = color;
        emitSelectionSignals();
        return;
    }

    DocumentState before = m_document;
    bool changed = false;
    for (Shape* shape : selectedShapes()) {
        if (shape->style.strokeColor == color) {
            continue;
        }
        shape->style.strokeColor = color;
        changed = true;
    }
    if (!changed) {
        return;
    }

    m_currentStyle.strokeColor = color;
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::setFillColor(const QColor& color) {
    if (!color.isValid()) {
        return;
    }

    if (m_document.selectedIds.isEmpty()) {
        if (m_currentStyle.fillColor == color) {
            return;
        }
        m_currentStyle.fillColor = color;
        emitSelectionSignals();
        return;
    }

    DocumentState before = m_document;
    bool changed = false;
    for (Shape* shape : selectedShapes()) {
        if (!shape->supportsFill() || shape->style.fillColor == color) {
            continue;
        }
        shape->style.fillColor = color;
        changed = true;
    }
    if (!changed) {
        return;
    }

    m_currentStyle.fillColor = color;
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::setPenWidth(int width) {
    width = std::clamp(width, 1, 20);
    if (m_document.selectedIds.isEmpty()) {
        if (m_currentStyle.penWidth == width) {
            return;
        }
        m_currentStyle.penWidth = width;
        emitSelectionSignals();
        return;
    }

    DocumentState before = m_document;
    bool changed = false;
    for (Shape* shape : selectedShapes()) {
        if (shape->style.penWidth == width) {
            continue;
        }
        shape->style.penWidth = width;
        changed = true;
    }
    if (!changed) {
        return;
    }

    m_currentStyle.penWidth = width;
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::setSelectionScale(qreal sx, qreal sy) {
    if (m_document.selectedIds.size() != 1) {
        return;
    }

    Shape* shape = findShapeById(*m_document.selectedIds.begin());
    if (!shape) {
        return;
    }

    sx = std::clamp(sx, 0.1, 20.0);
    sy = std::clamp(sy, 0.1, 20.0);
    if (qFuzzyCompare(shape->scaleX, sx) && qFuzzyCompare(shape->scaleY, sy)) {
        return;
    }

    DocumentState before = m_document;
    shape->scaleX = sx;
    shape->scaleY = sy;
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::setSelectionRotation(qreal degrees) {
    if (m_document.selectedIds.isEmpty()) {
        return;
    }

    DocumentState before = m_document;
    bool changed = false;
    for (Shape* shape : selectedShapes()) {
        if (qFuzzyCompare(shape->rotation + 1.0, degrees + 1.0)) {
            continue;
        }
        shape->rotation = degrees;
        changed = true;
    }
    if (!changed) {
        return;
    }

    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::rotateSelectionBy(qreal deltaDegrees) {
    if (m_document.selectedIds.isEmpty() || qFuzzyIsNull(deltaDegrees)) {
        return;
    }

    DocumentState before = m_document;
    for (Shape* shape : selectedShapes()) {
        shape->rotation += deltaDegrees;
    }
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::moveSelectionBy(int dx, int dy) {
    if (m_document.selectedIds.isEmpty() || (dx == 0 && dy == 0)) {
        return;
    }

    DocumentState before = m_document;
    moveSelectedByInternal(QPointF(dx, dy));
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::deleteSelection() {
    if (m_document.selectedIds.isEmpty()) {
        return;
    }

    DocumentState before = m_document;
    for (LayerData& layer : m_document.layers) {
        for (int index = layer.shapes.size() - 1; index >= 0; --index) {
            if (m_document.selectedIds.contains(layer.shapes[index].id)) {
                layer.shapes.removeAt(index);
            }
        }
    }
    m_document.selectedIds.clear();
    sanitizeDocument();
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::copySelection() {
    if (m_document.selectedIds.isEmpty()) {
        return;
    }

    DocumentState before = m_document;
    QSet<QString> newSelection;

    for (LayerData& layer : m_document.layers) {
        const int originalSize = layer.shapes.size();
        for (int index = 0; index < originalSize; ++index) {
            if (!m_document.selectedIds.contains(layer.shapes[index].id)) {
                continue;
            }

            Shape copy = layer.shapes[index];
            copy.regenerateId();
            copy.position += QPointF(20, 20);
            newSelection.insert(copy.id);
            layer.shapes.append(copy);
        }
    }

    if (newSelection.isEmpty()) {
        return;
    }

    m_document.selectedIds = newSelection;
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::clearAll() {
    bool hasShapes = false;
    for (const LayerData& layer : m_document.layers) {
        if (!layer.shapes.isEmpty()) {
            hasShapes = true;
            break;
        }
    }
    if (!hasShapes) {
        return;
    }

    DocumentState before = m_document;
    for (LayerData& layer : m_document.layers) {
        layer.shapes.clear();
    }
    m_document.selectedIds.clear();
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::undo() {
    if (m_undoStack.isEmpty()) {
        return;
    }

    m_redoStack.append(m_document);
    m_document = m_undoStack.takeLast();
    sanitizeDocument();
    cancelDraft();
    emitHistorySignals();
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::redo() {
    if (m_redoStack.isEmpty()) {
        return;
    }

    m_undoStack.append(m_document);
    m_document = m_redoStack.takeLast();
    sanitizeDocument();
    cancelDraft();
    emitHistorySignals();
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::addLayer() {
    DocumentState before = m_document;
    LayerData layer;
    layer.id = createLayerId();
    layer.name = createLayerName();
    m_document.activeLayerId = layer.id;
    m_document.layers.append(layer);
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::removeActiveLayer() {
    const int removeIndex = activeLayerIndex();
    if (removeIndex < 0) {
        return;
    }

    DocumentState before = m_document;
    QVector<Shape> movedShapes = m_document.layers[removeIndex].shapes;
    m_document.layers.removeAt(removeIndex);

    if (m_document.layers.isEmpty()) {
        LayerData layer;
        layer.id = createLayerId();
        layer.name = createLayerName();
        m_document.activeLayerId = layer.id;
        m_document.layers.append(layer);
    } else {
        const int targetIndex = std::clamp(removeIndex - 1, 0, static_cast<int>(m_document.layers.size()) - 1);
        for (const Shape& shape : movedShapes) {
            m_document.layers[targetIndex].shapes.append(shape);
        }
        m_document.activeLayerId = m_document.layers[targetIndex].id;
    }

    sanitizeDocument();
    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::moveActiveLayerUp() {
    const int index = activeLayerIndex();
    if (index < 0 || index >= m_document.layers.size() - 1) {
        return;
    }

    DocumentState before = m_document;
    m_document.layers.swapItemsAt(index, index + 1);
    pushUndoState(before);
    emitDocumentSignals();
}

void Canvas::moveActiveLayerDown() {
    const int index = activeLayerIndex();
    if (index <= 0) {
        return;
    }

    DocumentState before = m_document;
    m_document.layers.swapItemsAt(index, index - 1);
    pushUndoState(before);
    emitDocumentSignals();
}

void Canvas::setActiveLayerById(const QString& layerId) {
    if (layerId.isEmpty() || layerId == m_document.activeLayerId) {
        return;
    }

    for (const LayerData& layer : m_document.layers) {
        if (layer.id == layerId) {
            m_document.activeLayerId = layerId;
            emitDocumentSignals();
            return;
        }
    }
}

void Canvas::moveSelectionToActiveLayer() {
    if (m_document.selectedIds.isEmpty()) {
        return;
    }

    const int destinationIndex = activeLayerIndex();
    if (destinationIndex < 0) {
        return;
    }

    DocumentState before = m_document;
    QVector<Shape> movedShapes;
    for (int layerIndex = 0; layerIndex < m_document.layers.size(); ++layerIndex) {
        if (layerIndex == destinationIndex) {
            continue;
        }

        LayerData& layer = m_document.layers[layerIndex];
        for (int index = layer.shapes.size() - 1; index >= 0; --index) {
            if (!m_document.selectedIds.contains(layer.shapes[index].id)) {
                continue;
            }
            movedShapes.append(layer.shapes[index]);
            layer.shapes.removeAt(index);
        }
    }

    if (movedShapes.isEmpty()) {
        return;
    }

    for (int index = movedShapes.size() - 1; index >= 0; --index) {
        m_document.layers[destinationIndex].shapes.append(movedShapes[index]);
    }

    pushUndoState(before);
    emitDocumentSignals();
    emitSelectionSignals();
}

void Canvas::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(248, 249, 252));

    for (const LayerData& layer : m_document.layers) {
        for (const Shape& shape : layer.shapes) {
            QPen pen(shape.style.strokeColor, shape.style.penWidth);
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(pen);
            painter.setBrush(shape.supportsFill() ? QBrush(shape.style.fillColor) : Qt::NoBrush);
            painter.drawPath(shapePath(shape));

            if (m_document.selectedIds.contains(shape.id)) {
                QPen selectionPen(selectionColor(), 1, Qt::DashLine);
                painter.setPen(selectionPen);
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(shapeBounds(shape).adjusted(-4, -4, 4, 4));
            }
        }
    }

    if (m_document.selectedIds.size() > 1) {
        QPen pen(selectionColor(), 1, Qt::DashLine);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(selectionBounds().adjusted(-6, -6, 6, 6));
    }

    if (m_dragMode == DragMode::RubberBand && !m_rubberBandRect.isNull()) {
        QPen pen(selectionColor(), 1, Qt::DashLine);
        painter.setPen(pen);
        painter.setBrush(QColor(32, 106, 226, 25));
        painter.drawRect(m_rubberBandRect.normalized());
    }

    if (m_dragMode == DragMode::DrawingDrag && isDragTool()) {
        const IShapeDefinition* definition = currentDefinition();
        if (definition) {
            const ShapeSeed seed = definition->createFromDrag(m_dragStartScene, m_previewScenePos);
            if (seed.isValid()) {
                const Shape preview = createShape(definition, seed);
                QPen pen(preview.style.strokeColor, preview.style.penWidth, Qt::DashLine);
                pen.setCapStyle(Qt::RoundCap);
                pen.setJoinStyle(Qt::RoundJoin);
                painter.setPen(pen);
                painter.setBrush(preview.supportsFill() ? QBrush(preview.style.fillColor) : Qt::NoBrush);
                painter.drawPath(shapePath(preview));
            }
        }
    }

    if (!m_draftPoints.isEmpty() && isPointTool()) {
        QPen pen(m_currentStyle.strokeColor, m_currentStyle.penWidth, Qt::DashLine);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);

        QPainterPath previewPath;
        previewPath.moveTo(m_draftPoints.first());
        for (int index = 1; index < m_draftPoints.size(); ++index) {
            previewPath.lineTo(m_draftPoints[index]);
        }
        previewPath.lineTo(m_previewScenePos);
        painter.drawPath(previewPath);
    }
}

void Canvas::mousePressEvent(QMouseEvent* event) {
    setFocus();
    const QPointF scenePoint = event->pos();
    m_previewScenePos = scenePoint;

    if (isPointTool()) {
        if (event->button() == Qt::RightButton) {
            finishPointDraft();
            return;
        }

        if (event->button() == Qt::LeftButton) {
            if (m_draftPoints.isEmpty() || QLineF(m_draftPoints.last(), scenePoint).length() > 1.0) {
                m_draftPoints.append(scenePoint);
            }
            update();
        }
        return;
    }

    if (event->button() != Qt::LeftButton) {
        return;
    }

    if (isDragTool()) {
        m_dragMode = DragMode::DrawingDrag;
        m_dragStartScene = scenePoint;
        m_previewScenePos = scenePoint;
        update();
        return;
    }

    Shape* hitShape = topShapeAt(scenePoint);
    const bool ctrlPressed = event->modifiers().testFlag(Qt::ControlModifier);

    if (hitShape) {
        const QString hitId = hitShape->id;
        if (ctrlPressed) {
            QSet<QString> ids = m_document.selectedIds;
            if (ids.contains(hitId)) {
                ids.remove(hitId);
            } else {
                ids.insert(hitId);
            }
            setSelection(ids);
            return;
        }

        if (!m_document.selectedIds.contains(hitId)) {
            selectOnly(hitId);
        }

        m_dragMode = DragMode::MovingSelection;
        m_lastScenePos = scenePoint;
        m_pendingDocument = m_document;
        m_hasPendingDocument = true;
        m_interactionChanged = false;
        return;
    }

    if (!ctrlPressed) {
        clearSelection();
    }
    m_dragMode = DragMode::RubberBand;
    m_dragStartScene = scenePoint;
    m_rubberBandRect = QRectF(scenePoint, scenePoint);
}

void Canvas::mouseMoveEvent(QMouseEvent* event) {
    const QPointF scenePoint = event->pos();
    m_previewScenePos = scenePoint;

    if (m_dragMode == DragMode::DrawingDrag) {
        update();
        return;
    }

    if (m_dragMode == DragMode::MovingSelection) {
        const QPointF delta = scenePoint - m_lastScenePos;
        if (!qFuzzyIsNull(delta.x()) || !qFuzzyIsNull(delta.y())) {
            moveSelectedByInternal(delta);
            m_lastScenePos = scenePoint;
            m_interactionChanged = true;
            update();
        }
        return;
    }

    if (m_dragMode == DragMode::RubberBand) {
        m_rubberBandRect = QRectF(m_dragStartScene, scenePoint).normalized();
        update();
        return;
    }

    if (isPointTool() && !m_draftPoints.isEmpty()) {
        update();
    }
}

void Canvas::mouseReleaseEvent(QMouseEvent* event) {
    const QPointF scenePoint = event->pos();

    if (m_dragMode == DragMode::DrawingDrag && event->button() == Qt::LeftButton) {
        m_dragMode = DragMode::None;
        const IShapeDefinition* definition = currentDefinition();
        if (definition && activeLayer()) {
            const ShapeSeed seed = definition->createFromDrag(m_dragStartScene, scenePoint);
            if (seed.isValid()) {
                Shape shape = createShape(definition, seed);
                if (!shouldSkipShape(shape)) {
                    DocumentState before = m_document;
                    activeLayer()->shapes.append(shape);
                    selectOnly(shape.id);
                    pushUndoState(before);
                    emitDocumentSignals();
                }
            }
        }
        update();
        return;
    }

    if (m_dragMode == DragMode::MovingSelection && event->button() == Qt::LeftButton) {
        m_dragMode = DragMode::None;
        if (m_hasPendingDocument && m_interactionChanged) {
            pushUndoState(m_pendingDocument);
            emitDocumentSignals();
            emitSelectionSignals();
        }
        m_hasPendingDocument = false;
        m_interactionChanged = false;
        update();
        return;
    }

    if (m_dragMode == DragMode::RubberBand && event->button() == Qt::LeftButton) {
        m_dragMode = DragMode::None;
        const QRectF selectionRect = m_rubberBandRect.normalized();
        QSet<QString> ids = event->modifiers().testFlag(Qt::ControlModifier) ? m_document.selectedIds : QSet<QString>();

        for (const LayerData& layer : m_document.layers) {
            for (const Shape& shape : layer.shapes) {
                if (selectionRect.intersects(shapeBounds(shape))) {
                    ids.insert(shape.id);
                }
            }
        }
        setSelection(ids);
        m_rubberBandRect = QRectF();
        update();
    }
}

void Canvas::mouseDoubleClickEvent(QMouseEvent* event) {
    if (!isPointTool() || event->button() != Qt::LeftButton) {
        return;
    }

    if (m_draftPoints.isEmpty() || QLineF(m_draftPoints.last(), event->pos()).length() > 1.0) {
        m_draftPoints.append(event->pos());
    }
    finishPointDraft();
}

void Canvas::keyPressEvent(QKeyEvent* event) {
    if (event->matches(QKeySequence::Undo)) {
        undo();
        return;
    }
    if (event->matches(QKeySequence::Redo)
        || (event->modifiers().testFlag(Qt::ControlModifier) && event->key() == Qt::Key_Y)) {
        redo();
        return;
    }

    if (event->key() == Qt::Key_Delete) {
        deleteSelection();
        return;
    }

    if (event->key() == Qt::Key_Escape) {
        cancelDraft();
        return;
    }

    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && isPointTool()) {
        finishPointDraft();
        return;
    }

    switch (event->key()) {
    case Qt::Key_Left:
        moveSelectionBy(-1, 0);
        return;
    case Qt::Key_Right:
        moveSelectionBy(1, 0);
        return;
    case Qt::Key_Up:
        moveSelectionBy(0, -1);
        return;
    case Qt::Key_Down:
        moveSelectionBy(0, 1);
        return;
    default:
        break;
    }

    QWidget::keyPressEvent(event);
}

void Canvas::initializeDocument() {
    m_document.layers.clear();
    m_document.selectedIds.clear();
    LayerData layer;
    layer.id = createLayerId();
    layer.name = createLayerName();
    m_document.activeLayerId = layer.id;
    m_document.layers.append(layer);
}

void Canvas::sanitizeDocument() {
    if (m_document.layers.isEmpty()) {
        initializeDocument();
        return;
    }

    bool activeExists = false;
    QSet<QString> validIds;
    for (LayerData& layer : m_document.layers) {
        if (layer.id == m_document.activeLayerId) {
            activeExists = true;
        }
        for (Shape& shape : layer.shapes) {
            shape.bindDefinition(m_registry ? m_registry->definition(shape.typeId) : nullptr);
            if (shape.isValid()) {
                validIds.insert(shape.id);
            }
        }
    }

    if (!activeExists) {
        m_document.activeLayerId = m_document.layers.last().id;
    }

    QSet<QString> sanitizedSelection;
    for (const QString& id : m_document.selectedIds) {
        if (validIds.contains(id)) {
            sanitizedSelection.insert(id);
        }
    }
    m_document.selectedIds = sanitizedSelection;
}

QString Canvas::createLayerName() {
    return QStringLiteral("Слой %1").arg(m_nextLayerNumber++);
}

LayerData* Canvas::activeLayer() {
    for (LayerData& layer : m_document.layers) {
        if (layer.id == m_document.activeLayerId) {
            return &layer;
        }
    }
    return nullptr;
}

const LayerData* Canvas::activeLayer() const {
    for (const LayerData& layer : m_document.layers) {
        if (layer.id == m_document.activeLayerId) {
            return &layer;
        }
    }
    return nullptr;
}

int Canvas::activeLayerIndex() const {
    for (int index = 0; index < m_document.layers.size(); ++index) {
        if (m_document.layers[index].id == m_document.activeLayerId) {
            return index;
        }
    }
    return -1;
}

Shape* Canvas::findShapeById(const QString& id) {
    for (LayerData& layer : m_document.layers) {
        for (Shape& shape : layer.shapes) {
            if (shape.id == id) {
                return &shape;
            }
        }
    }
    return nullptr;
}

const Shape* Canvas::findShapeById(const QString& id) const {
    for (const LayerData& layer : m_document.layers) {
        for (const Shape& shape : layer.shapes) {
            if (shape.id == id) {
                return &shape;
            }
        }
    }
    return nullptr;
}

Shape* Canvas::topShapeAt(const QPointF& scenePoint) {
    for (auto layerIt = m_document.layers.rbegin(); layerIt != m_document.layers.rend(); ++layerIt) {
        for (auto shapeIt = layerIt->shapes.rbegin(); shapeIt != layerIt->shapes.rend(); ++shapeIt) {
            if (shapeContains(*shapeIt, scenePoint)) {
                return &(*shapeIt);
            }
        }
    }
    return nullptr;
}

QVector<Shape*> Canvas::selectedShapes() {
    QVector<Shape*> shapes;
    for (LayerData& layer : m_document.layers) {
        for (Shape& shape : layer.shapes) {
            if (m_document.selectedIds.contains(shape.id)) {
                shapes.append(&shape);
            }
        }
    }
    return shapes;
}

QVector<const Shape*> Canvas::selectedShapes() const {
    QVector<const Shape*> shapes;
    for (const LayerData& layer : m_document.layers) {
        for (const Shape& shape : layer.shapes) {
            if (m_document.selectedIds.contains(shape.id)) {
                shapes.append(&shape);
            }
        }
    }
    return shapes;
}

QRectF Canvas::selectionBounds() const {
    QRectF bounds;
    bool initialized = false;
    for (const Shape* shape : selectedShapes()) {
        if (!initialized) {
            bounds = shapeBounds(*shape);
            initialized = true;
        } else {
            bounds = bounds.united(shapeBounds(*shape));
        }
    }
    return bounds;
}

void Canvas::setSelection(const QSet<QString>& ids) {
    if (ids == m_document.selectedIds) {
        return;
    }
    m_document.selectedIds = ids;
    emitSelectionSignals();
}

void Canvas::selectOnly(const QString& id) {
    QSet<QString> ids;
    if (!id.isEmpty()) {
        ids.insert(id);
    }
    setSelection(ids);
}

void Canvas::clearSelection() {
    setSelection({});
}

void Canvas::pushUndoState(const DocumentState& before) {
    m_undoStack.append(before);
    if (m_undoStack.size() > 100) {
        m_undoStack.removeFirst();
    }
    m_redoStack.clear();
    emitHistorySignals();
}

void Canvas::emitHistorySignals() {
    emit historyStateChanged(canUndo(), canRedo());
}

void Canvas::emitDocumentSignals() {
    update();
    emit documentStateChanged();
}

void Canvas::emitSelectionSignals() {
    update();
    emit selectionStateChanged();
}

void Canvas::cancelDraft() {
    m_draftPoints.clear();
    m_dragMode = DragMode::None;
    m_rubberBandRect = QRectF();
    m_hasPendingDocument = false;
    m_interactionChanged = false;
    update();
}

void Canvas::finishPointDraft() {
    if (!isPointTool()) {
        return;
    }

    const IShapeDefinition* definition = currentDefinition();
    if (!definition || !activeLayer()) {
        cancelDraft();
        return;
    }

    QVector<QPointF> points = m_draftPoints;
    if (points.size() >= 2 && QLineF(points[points.size() - 1], points[points.size() - 2]).length() < 1.0) {
        points.removeLast();
    }

    if (points.size() < definition->minimumPointCount()) {
        cancelDraft();
        return;
    }

    const ShapeSeed seed = definition->createFromPoints(points);
    cancelDraft();
    if (!seed.isValid()) {
        return;
    }

    DocumentState before = m_document;
    Shape shape = createShape(definition, seed);
    activeLayer()->shapes.append(shape);
    selectOnly(shape.id);
    pushUndoState(before);
    emitDocumentSignals();
}

void Canvas::moveSelectedByInternal(const QPointF& delta) {
    for (Shape* shape : selectedShapes()) {
        shape->position += delta;
    }
}

const IShapeDefinition* Canvas::currentDefinition() const {
    return m_registry ? m_registry->definition(m_currentToolId) : nullptr;
}

bool Canvas::isSelectMode() const {
    return m_currentToolId.isEmpty();
}

bool Canvas::isPointTool() const {
    const IShapeDefinition* definition = currentDefinition();
    return definition && definition->creationMode() == ShapeCreationMode::Points;
}

bool Canvas::isDragTool() const {
    const IShapeDefinition* definition = currentDefinition();
    return definition && definition->creationMode() == ShapeCreationMode::Drag;
}

Shape Canvas::createShape(const IShapeDefinition* definition, const ShapeSeed& seed) const {
    Shape shape;
    shape.id = createShapeId();
    shape.typeId = definition ? definition->typeId() : QString();
    shape.bindDefinition(definition);
    shape.geometry = seed.geometry;
    shape.position = seed.position;
    shape.style = m_currentStyle;
    return shape;
}

QJsonObject Canvas::serializeDocument() const {
    QJsonObject root;
    root["version"] = 1;
    root["activeLayerId"] = m_document.activeLayerId;

    QJsonArray layersArray;
    for (const LayerData& layer : m_document.layers) {
        QJsonObject layerObject;
        layerObject["id"] = layer.id;
        layerObject["name"] = layer.name;

        QJsonArray shapesArray;
        for (const Shape& shape : layer.shapes) {
            QJsonObject shapeObject;
            shapeObject["id"] = shape.id;
            shapeObject["type"] = shape.typeId;
            shapeObject["position"] = pointToJson(shape.position);
            shapeObject["rotation"] = shape.rotation;
            shapeObject["scaleX"] = shape.scaleX;
            shapeObject["scaleY"] = shape.scaleY;
            shapeObject["style"] = styleToJson(shape.style);
            shapeObject["geometry"] = shape.geometry;
            shapesArray.append(shapeObject);
        }

        layerObject["shapes"] = shapesArray;
        layersArray.append(layerObject);
    }

    root["layers"] = layersArray;
    return root;
}

bool Canvas::deserializeDocument(const QJsonObject& object, QStringList* skippedTypes, QString* errorMessage) {
    if (object.value("version").toInt(-1) != 1 || !object.contains("layers")) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Неподдерживаемый формат файла.");
        }
        return false;
    }

    DocumentState nextDocument;
    nextDocument.activeLayerId = object.value("activeLayerId").toString();

    const QJsonArray layersArray = object.value("layers").toArray();
    for (const QJsonValue& layerValue : layersArray) {
        const QJsonObject layerObject = layerValue.toObject();
        LayerData layer;
        layer.id = layerObject.value("id").toString(createLayerId());
        layer.name = layerObject.value("name").toString(QStringLiteral("Слой"));

        const QJsonArray shapesArray = layerObject.value("shapes").toArray();
        for (const QJsonValue& shapeValue : shapesArray) {
            const QJsonObject shapeObject = shapeValue.toObject();
            const QString typeId = shapeObject.value("type").toString();
            const IShapeDefinition* definition = m_registry ? m_registry->definition(typeId) : nullptr;
            if (!definition) {
                if (skippedTypes) {
                    skippedTypes->append(typeId);
                }
                continue;
            }

            ShapeStyle style;
            if (!styleFromJson(shapeObject.value("style").toObject(), &style)) {
                continue;
            }

            Shape shape;
            shape.id = shapeObject.value("id").toString(createShapeId());
            shape.typeId = typeId;
            shape.bindDefinition(definition);
            shape.geometry = shapeObject.value("geometry").toObject();
            shape.position = pointFromJson(shapeObject.value("position"));
            shape.rotation = shapeObject.value("rotation").toDouble();
            shape.scaleX = std::clamp(shapeObject.value("scaleX").toDouble(1.0), 0.1, 20.0);
            shape.scaleY = std::clamp(shapeObject.value("scaleY").toDouble(1.0), 0.1, 20.0);
            shape.style = style;

            if (!shape.isValid()) {
                continue;
            }
            layer.shapes.append(shape);
        }

        nextDocument.layers.append(layer);
    }

    if (nextDocument.layers.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("После загрузки не осталось ни одной корректной фигуры или слоя.");
        }
        return false;
    }

    m_document = nextDocument;
    sanitizeDocument();
    return true;
}
