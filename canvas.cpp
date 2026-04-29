#include "canvas.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>

#include <algorithm>

namespace {

bool isDragTool(ToolType tool) {
    return tool == ToolType::Line
        || tool == ToolType::Ellipse
        || tool == ToolType::Rectangle;
}

bool isPointTool(ToolType tool) {
    return tool == ToolType::Polyline
        || tool == ToolType::Polygon;
}

bool shouldSkipDragShape(const Shape& shape) {
    const QRectF bounds = shapeBounds(shape);
    return bounds.width() < 2.0 && bounds.height() < 2.0;
}

QColor selectionColor() {
    return QColor(32, 106, 226);
}

} // namespace

Canvas::Canvas(QWidget* parent)
    : QWidget(parent) {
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
            if (m_document.selectedIds.contains((*shapeIt)->id())) {
                return shapeIt->get();
            }
        }
    }
    return nullptr;
}

ShapeStyle Canvas::currentStyle() const {
    return m_currentStyle;
}

ToolType Canvas::tool() const {
    return m_tool;
}

bool Canvas::canUndo() const {
    return !m_undoStack.isEmpty();
}

bool Canvas::canRedo() const {
    return !m_redoStack.isEmpty();
}

void Canvas::setTool(ToolType tool) {
    if (m_tool == tool) {
        return;
    }

    cancelDraft();
    m_dragMode = DragMode::None;
    m_tool = tool;
    emit activeToolChanged(m_tool);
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
        ShapeStyle style = shape->style();
        if (style.strokeColor == color) {
            continue;
        }
        style.strokeColor = color;
        shape->setStyle(style);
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
        if (!shapeSupportsFill(shape->kind())) {
            continue;
        }

        ShapeStyle style = shape->style();
        if (style.fillColor == color) {
            continue;
        }
        style.fillColor = color;
        shape->setStyle(style);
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
        ShapeStyle style = shape->style();
        if (style.penWidth == width) {
            continue;
        }
        style.penWidth = width;
        shape->setStyle(style);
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
    if (qFuzzyCompare(shape->scaleX(), sx) && qFuzzyCompare(shape->scaleY(), sy)) {
        return;
    }

    DocumentState before = m_document;
    shape->setScale(sx, sy);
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
        if (qFuzzyCompare(shape->rotation() + 1.0, degrees + 1.0)) {
            continue;
        }
        shape->setRotation(degrees);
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
        shape->rotateBy(deltaDegrees);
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
        for (int index = static_cast<int>(layer.shapes.size()) - 1; index >= 0; --index) {
            if (m_document.selectedIds.contains(layer.shapes[index]->id())) {
                layer.shapes.erase(layer.shapes.begin() + index);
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
        const int originalSize = static_cast<int>(layer.shapes.size());
        for (int index = 0; index < originalSize; ++index) {
            if (!m_document.selectedIds.contains(layer.shapes[index]->id())) {
                continue;
            }

            std::unique_ptr<Shape> copy = layer.shapes[index]->clone();
            copy->regenerateId();
            copy->moveBy(QPointF(20, 20));
            newSelection.insert(copy->id());
            layer.shapes.push_back(std::move(copy));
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
        if (!layer.shapes.empty()) {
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
    LayerData layer(createLayerName());
    m_document.activeLayerId = layer.id;
    m_document.layers.append(std::move(layer));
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
    std::vector<std::unique_ptr<Shape>> movedShapes;
    movedShapes.reserve(m_document.layers[removeIndex].shapes.size());
    while (!m_document.layers[removeIndex].shapes.empty()) {
        movedShapes.push_back(std::move(m_document.layers[removeIndex].shapes.back()));
        m_document.layers[removeIndex].shapes.pop_back();
    }

    m_document.layers.remove(removeIndex);
    if (m_document.layers.isEmpty()) {
        LayerData fallback(createLayerName());
        m_document.activeLayerId = fallback.id;
        m_document.layers.append(std::move(fallback));
    } else {
        const int targetIndex = std::clamp(removeIndex - 1, 0, static_cast<int>(m_document.layers.size()) - 1);
        for (std::unique_ptr<Shape>& shape : movedShapes) {
            m_document.layers[targetIndex].shapes.push_back(std::move(shape));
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
    if (index < 0 || index >= static_cast<int>(m_document.layers.size()) - 1) {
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
    std::vector<std::unique_ptr<Shape>> movedShapes;

    for (int layerIndex = 0; layerIndex < static_cast<int>(m_document.layers.size()); ++layerIndex) {
        if (layerIndex == destinationIndex) {
            continue;
        }

        LayerData& layer = m_document.layers[layerIndex];
        for (int index = static_cast<int>(layer.shapes.size()) - 1; index >= 0; --index) {
            if (!m_document.selectedIds.contains(layer.shapes[index]->id())) {
                continue;
            }

            movedShapes.push_back(std::move(layer.shapes[index]));
            layer.shapes.erase(layer.shapes.begin() + index);
        }
    }

    if (movedShapes.empty()) {
        return;
    }

    for (int index = static_cast<int>(movedShapes.size()) - 1; index >= 0; --index) {
        m_document.layers[destinationIndex].shapes.push_back(std::move(movedShapes[index]));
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
        for (const std::unique_ptr<Shape>& shape : layer.shapes) {
            const ShapeStyle style = shape->style();
            QPen pen(style.strokeColor, style.penWidth);
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(pen);
            painter.setBrush(shapeSupportsFill(shape->kind()) ? QBrush(style.fillColor) : Qt::NoBrush);
            painter.drawPath(shapePath(*shape));

            if (m_document.selectedIds.contains(shape->id())) {
                QPen selectionPen(selectionColor(), 1, Qt::DashLine);
                painter.setPen(selectionPen);
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(shapeBounds(*shape).adjusted(-4, -4, 4, 4));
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

    if (m_dragMode == DragMode::DrawingDrag && isDragTool(m_tool)) {
        std::unique_ptr<Shape> preview = createDragShape(m_tool, m_dragStartScene, m_previewScenePos, m_currentStyle);
        if (preview) {
            QPen pen(preview->style().strokeColor, preview->style().penWidth, Qt::DashLine);
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(pen);
            painter.setBrush(shapeSupportsFill(preview->kind()) ? QBrush(preview->style().fillColor) : Qt::NoBrush);
            painter.drawPath(shapePath(*preview));
        }
    }

    if (!m_draftPoints.isEmpty() && isPointTool(m_tool)) {
        QPen pen(m_currentStyle.strokeColor, m_currentStyle.penWidth, Qt::DashLine);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(shapeSupportsFill(m_tool == ToolType::Polygon ? ShapeKind::Polygon : ShapeKind::Polyline)
                             ? QBrush(m_currentStyle.fillColor)
                             : Qt::NoBrush);

        QPainterPath previewPath;
        previewPath.moveTo(m_draftPoints.first());
        for (int index = 1; index < m_draftPoints.size(); ++index) {
            previewPath.lineTo(m_draftPoints[index]);
        }
        previewPath.lineTo(m_previewScenePos);
        if (m_tool == ToolType::Polygon && m_draftPoints.size() > 1) {
            previewPath.lineTo(m_draftPoints.first());
        }
        painter.drawPath(previewPath);
    }
}

void Canvas::mousePressEvent(QMouseEvent* event) {
    setFocus();
    const QPointF scenePoint = event->pos();
    m_previewScenePos = scenePoint;

    if (isPointTool(m_tool)) {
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

    if (isDragTool(m_tool)) {
        m_dragMode = DragMode::DrawingDrag;
        m_dragStartScene = scenePoint;
        m_previewScenePos = scenePoint;
        update();
        return;
    }

    Shape* hitShape = topShapeAt(scenePoint);
    const bool ctrlPressed = event->modifiers().testFlag(Qt::ControlModifier);

    if (hitShape) {
        const QString hitId = hitShape->id();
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

    if (isPointTool(m_tool) && !m_draftPoints.isEmpty()) {
        update();
    }
}

void Canvas::mouseReleaseEvent(QMouseEvent* event) {
    const QPointF scenePoint = event->pos();

    if (m_dragMode == DragMode::DrawingDrag && event->button() == Qt::LeftButton) {
        m_dragMode = DragMode::None;
        std::unique_ptr<Shape> shape = createDragShape(m_tool, m_dragStartScene, scenePoint, m_currentStyle);
        if (shape && !shouldSkipDragShape(*shape) && activeLayer()) {
            DocumentState before = m_document;
            const QString newId = shape->id();
            activeLayer()->shapes.push_back(std::move(shape));
            selectOnly(newId);
            pushUndoState(before);
            emitDocumentSignals();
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
            for (const std::unique_ptr<Shape>& shape : layer.shapes) {
                if (selectionRect.intersects(shapeBounds(*shape))) {
                    ids.insert(shape->id());
                }
            }
        }
        setSelection(ids);
        m_rubberBandRect = QRectF();
        update();
    }
}

void Canvas::mouseDoubleClickEvent(QMouseEvent* event) {
    if (!isPointTool(m_tool) || event->button() != Qt::LeftButton) {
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

    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && isPointTool(m_tool)) {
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
    LayerData layer(createLayerName());
    m_document.activeLayerId = layer.id;
    m_document.layers.append(std::move(layer));
}

void Canvas::sanitizeDocument() {
    if (m_document.layers.isEmpty()) {
        initializeDocument();
        return;
    }

    bool activeExists = false;
    QSet<QString> validIds;
    for (const LayerData& layer : m_document.layers) {
        if (layer.id == m_document.activeLayerId) {
            activeExists = true;
        }
        for (const std::unique_ptr<Shape>& shape : layer.shapes) {
            validIds.insert(shape->id());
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
    for (int index = 0; index < static_cast<int>(m_document.layers.size()); ++index) {
        if (m_document.layers[index].id == m_document.activeLayerId) {
            return index;
        }
    }
    return -1;
}

Shape* Canvas::findShapeById(const QString& id) {
    for (LayerData& layer : m_document.layers) {
        for (const std::unique_ptr<Shape>& shape : layer.shapes) {
            if (shape->id() == id) {
                return shape.get();
            }
        }
    }
    return nullptr;
}

const Shape* Canvas::findShapeById(const QString& id) const {
    for (const LayerData& layer : m_document.layers) {
        for (const std::unique_ptr<Shape>& shape : layer.shapes) {
            if (shape->id() == id) {
                return shape.get();
            }
        }
    }
    return nullptr;
}

Shape* Canvas::topShapeAt(const QPointF& scenePoint) const {
    for (auto layerIt = m_document.layers.crbegin(); layerIt != m_document.layers.crend(); ++layerIt) {
        for (auto shapeIt = layerIt->shapes.crbegin(); shapeIt != layerIt->shapes.crend(); ++shapeIt) {
            if (shapeContains(*(*shapeIt), scenePoint)) {
                return shapeIt->get();
            }
        }
    }
    return nullptr;
}

QVector<Shape*> Canvas::selectedShapes() {
    QVector<Shape*> shapes;
    for (LayerData& layer : m_document.layers) {
        for (const std::unique_ptr<Shape>& shape : layer.shapes) {
            if (m_document.selectedIds.contains(shape->id())) {
                shapes.push_back(shape.get());
            }
        }
    }
    return shapes;
}

QVector<const Shape*> Canvas::selectedShapes() const {
    QVector<const Shape*> shapes;
    for (const LayerData& layer : m_document.layers) {
        for (const std::unique_ptr<Shape>& shape : layer.shapes) {
            if (m_document.selectedIds.contains(shape->id())) {
                shapes.push_back(shape.get());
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
    if (!isPointTool(m_tool)) {
        return;
    }

    QVector<QPointF> points = m_draftPoints;
    if (points.size() >= 2 && QLineF(points[points.size() - 1], points[points.size() - 2]).length() < 1.0) {
        points.removeLast();
    }

    const int requiredPoints = m_tool == ToolType::Polyline ? 2 : 3;
    if (points.size() < requiredPoints) {
        cancelDraft();
        return;
    }

    std::unique_ptr<Shape> shape = createPointShape(m_tool, points, m_currentStyle);
    cancelDraft();
    if (!shape || !activeLayer()) {
        return;
    }

    DocumentState before = m_document;
    const QString newId = shape->id();
    activeLayer()->shapes.push_back(std::move(shape));
    selectOnly(newId);
    pushUndoState(before);
    emitDocumentSignals();
}

void Canvas::moveSelectedByInternal(const QPointF& delta) {
    for (Shape* shape : selectedShapes()) {
        shape->moveBy(delta);
    }
}
