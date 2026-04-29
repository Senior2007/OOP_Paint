#include "shape.h"

#include <QPainterPathStroker>
#include <QPolygonF>
#include <QUuid>

#include <algorithm>

namespace {

QString createId() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QPointF centerForPoints(const QVector<QPointF>& points) {
    if (points.isEmpty()) {
        return {};
    }

    QRectF bounds(points.first(), points.first());
    for (const QPointF& point : points) {
        bounds = bounds.united(QRectF(point, point));
    }
    return bounds.center();
}

QVector<QPointF> toLocalPoints(const QVector<QPointF>& scenePoints, const QPointF& center) {
    QVector<QPointF> localPoints;
    localPoints.reserve(scenePoints.size());
    for (const QPointF& point : scenePoints) {
        localPoints.append(point - center);
    }
    return localPoints;
}

QRectF localRectFromSceneRect(const QRectF& sceneRect, QPointF* centerOut) {
    const QRectF normalized = sceneRect.normalized();
    const QPointF center = normalized.center();
    if (centerOut) {
        *centerOut = center;
    }
    return QRectF(normalized.topLeft() - center, normalized.size());
}

qreal clampScale(qreal value) {
    return std::clamp(value, 0.1, 20.0);
}

} // namespace

bool operator==(const ShapeStyle& lhs, const ShapeStyle& rhs) {
    return lhs.strokeColor == rhs.strokeColor
        && lhs.fillColor == rhs.fillColor
        && lhs.penWidth == rhs.penWidth;
}

Shape::Shape(const ShapeStyle& style)
    : m_id(createId()),
      m_style(style) {
}

QString Shape::id() const {
    return m_id;
}

void Shape::regenerateId() {
    m_id = createId();
}

ShapeStyle Shape::style() const {
    return m_style;
}

void Shape::setStyle(const ShapeStyle& style) {
    m_style = style;
}

QPointF Shape::position() const {
    return m_position;
}

void Shape::setPosition(const QPointF& position) {
    m_position = position;
}

void Shape::moveBy(const QPointF& delta) {
    m_position += delta;
}

qreal Shape::rotation() const {
    return m_rotation;
}

void Shape::setRotation(qreal degrees) {
    m_rotation = degrees;
}

void Shape::rotateBy(qreal deltaDegrees) {
    m_rotation += deltaDegrees;
}

qreal Shape::scaleX() const {
    return m_scaleX;
}

qreal Shape::scaleY() const {
    return m_scaleY;
}

void Shape::setScale(qreal sx, qreal sy) {
    m_scaleX = clampScale(sx);
    m_scaleY = clampScale(sy);
}

LineShape::LineShape(const QPointF& startScene, const QPointF& endScene, const ShapeStyle& style)
    : Shape(style) {
    m_position = (startScene + endScene) / 2.0;
    m_startLocal = startScene - m_position;
    m_endLocal = endScene - m_position;
}

ShapeKind LineShape::kind() const {
    return ShapeKind::Line;
}

QString LineShape::displayName() const {
    return QStringLiteral("Отрезок");
}

std::unique_ptr<Shape> LineShape::clone() const {
    return std::make_unique<LineShape>(*this);
}

QPainterPath LineShape::localPath() const {
    QPainterPath path;
    path.moveTo(m_startLocal);
    path.lineTo(m_endLocal);
    return path;
}

QRectF LineShape::localGeometryBounds() const {
    return localPath().boundingRect();
}

PolylineShape::PolylineShape(const QVector<QPointF>& scenePoints, const ShapeStyle& style)
    : Shape(style) {
    m_position = centerForPoints(scenePoints);
    m_pointsLocal = toLocalPoints(scenePoints, m_position);
}

ShapeKind PolylineShape::kind() const {
    return ShapeKind::Polyline;
}

QString PolylineShape::displayName() const {
    return QStringLiteral("Ломаная");
}

std::unique_ptr<Shape> PolylineShape::clone() const {
    return std::make_unique<PolylineShape>(*this);
}

QPainterPath PolylineShape::localPath() const {
    QPainterPath path;
    if (m_pointsLocal.isEmpty()) {
        return path;
    }

    path.moveTo(m_pointsLocal.first());
    for (int index = 1; index < m_pointsLocal.size(); ++index) {
        path.lineTo(m_pointsLocal[index]);
    }
    return path;
}

QRectF PolylineShape::localGeometryBounds() const {
    return localPath().boundingRect();
}

PolygonShape::PolygonShape(const QVector<QPointF>& scenePoints, const ShapeStyle& style)
    : Shape(style) {
    m_position = centerForPoints(scenePoints);
    m_pointsLocal = toLocalPoints(scenePoints, m_position);
}

ShapeKind PolygonShape::kind() const {
    return ShapeKind::Polygon;
}

QString PolygonShape::displayName() const {
    return QStringLiteral("Многоугольник");
}

std::unique_ptr<Shape> PolygonShape::clone() const {
    return std::make_unique<PolygonShape>(*this);
}

QPainterPath PolygonShape::localPath() const {
    QPainterPath path;
    if (m_pointsLocal.isEmpty()) {
        return path;
    }

    path.addPolygon(QPolygonF(m_pointsLocal));
    path.closeSubpath();
    return path;
}

QRectF PolygonShape::localGeometryBounds() const {
    return localPath().boundingRect();
}

RectangleShape::RectangleShape(const QRectF& sceneRect, const ShapeStyle& style)
    : Shape(style) {
    m_localRect = localRectFromSceneRect(sceneRect, &m_position);
}

ShapeKind RectangleShape::kind() const {
    return ShapeKind::Rectangle;
}

QString RectangleShape::displayName() const {
    return QStringLiteral("Прямоугольник");
}

std::unique_ptr<Shape> RectangleShape::clone() const {
    return std::make_unique<RectangleShape>(*this);
}

QPainterPath RectangleShape::localPath() const {
    QPainterPath path;
    path.addRect(m_localRect.normalized());
    return path;
}

QRectF RectangleShape::localGeometryBounds() const {
    return m_localRect.normalized();
}

EllipseShape::EllipseShape(const QRectF& sceneRect, const ShapeStyle& style)
    : Shape(style) {
    m_localRect = localRectFromSceneRect(sceneRect, &m_position);
}

ShapeKind EllipseShape::kind() const {
    return ShapeKind::Ellipse;
}

QString EllipseShape::displayName() const {
    return QStringLiteral("Эллипс");
}

std::unique_ptr<Shape> EllipseShape::clone() const {
    return std::make_unique<EllipseShape>(*this);
}

QPainterPath EllipseShape::localPath() const {
    QPainterPath path;
    path.addEllipse(m_localRect.normalized());
    return path;
}

QRectF EllipseShape::localGeometryBounds() const {
    return m_localRect.normalized();
}

LayerData::LayerData()
    : id(createId()),
      name(QStringLiteral("Слой")) {
}

LayerData::LayerData(const QString& layerName)
    : id(createId()),
      name(layerName) {
}

LayerData::LayerData(const LayerData& other)
    : id(other.id),
      name(other.name) {
    shapes.reserve(other.shapes.size());
    for (const std::unique_ptr<Shape>& shape : other.shapes) {
        shapes.push_back(shape->clone());
    }
}

LayerData& LayerData::operator=(const LayerData& other) {
    if (this == &other) {
        return *this;
    }

    id = other.id;
    name = other.name;
    shapes.clear();
    shapes.reserve(other.shapes.size());
    for (const std::unique_ptr<Shape>& shape : other.shapes) {
        shapes.push_back(shape->clone());
    }
    return *this;
}

QTransform shapeTransform(const Shape& shape) {
    QTransform transform;
    transform.translate(shape.position().x(), shape.position().y());
    transform.rotate(shape.rotation());
    transform.scale(shape.scaleX(), shape.scaleY());
    return transform;
}

QPainterPath shapePath(const Shape& shape) {
    return shapeTransform(shape).map(shape.localPath());
}

QPainterPath shapeStrokePath(const Shape& shape, qreal extraPadding) {
    QPainterPathStroker stroker;
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    stroker.setWidth(std::max<qreal>(shape.style().penWidth + extraPadding, 8.0));
    return stroker.createStroke(shapePath(shape));
}

QRectF shapeBounds(const Shape& shape) {
    return shapePath(shape).boundingRect();
}

bool shapeContains(const Shape& shape, const QPointF& scenePoint) {
    const QPainterPath transformed = shapePath(shape);
    if (shapeSupportsFill(shape.kind()) && transformed.contains(scenePoint)) {
        return true;
    }
    return shapeStrokePath(shape).contains(scenePoint);
}

bool shapeSupportsFill(ShapeKind kind) {
    return kind == ShapeKind::Ellipse
        || kind == ShapeKind::Rectangle
        || kind == ShapeKind::Polygon;
}

QString toolDisplayName(ToolType tool) {
    switch (tool) {
    case ToolType::Select:
        return QStringLiteral("Выделение");
    case ToolType::Line:
        return QStringLiteral("Отрезок");
    case ToolType::Polyline:
        return QStringLiteral("Ломаная");
    case ToolType::Ellipse:
        return QStringLiteral("Эллипс");
    case ToolType::Rectangle:
        return QStringLiteral("Прямоугольник");
    case ToolType::Polygon:
        return QStringLiteral("Многоугольник");
    }
    return QStringLiteral("Инструмент");
}

QString shapeDisplayName(ShapeKind kind) {
    switch (kind) {
    case ShapeKind::Line:
        return QStringLiteral("Отрезок");
    case ShapeKind::Polyline:
        return QStringLiteral("Ломаная");
    case ShapeKind::Ellipse:
        return QStringLiteral("Эллипс");
    case ShapeKind::Rectangle:
        return QStringLiteral("Прямоугольник");
    case ShapeKind::Polygon:
        return QStringLiteral("Многоугольник");
    }
    return QStringLiteral("Фигура");
}

std::unique_ptr<Shape> createDragShape(ToolType tool, const QPointF& start, const QPointF& end, const ShapeStyle& style) {
    const QRectF rect(start, end);
    switch (tool) {
    case ToolType::Line:
        return std::make_unique<LineShape>(start, end, style);
    case ToolType::Ellipse:
        return std::make_unique<EllipseShape>(rect, style);
    case ToolType::Rectangle:
        return std::make_unique<RectangleShape>(rect, style);
    default:
        break;
    }
    return nullptr;
}

std::unique_ptr<Shape> createPointShape(ToolType tool, const QVector<QPointF>& points, const ShapeStyle& style) {
    switch (tool) {
    case ToolType::Polyline:
        return std::make_unique<PolylineShape>(points, style);
    case ToolType::Polygon:
        return std::make_unique<PolygonShape>(points, style);
    default:
        break;
    }
    return nullptr;
}

QSizeF effectiveShapeSize(const Shape& shape) {
    const QRectF baseBounds = shape.localGeometryBounds();
    return QSizeF(std::max<qreal>(1.0, baseBounds.width() * shape.scaleX()),
                  std::max<qreal>(1.0, baseBounds.height() * shape.scaleY()));
}
