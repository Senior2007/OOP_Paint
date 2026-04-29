#ifndef SHAPE_H
#define SHAPE_H

#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QTransform>
#include <QVector>

#include <memory>
#include <vector>

struct ShapeStyle {
    QColor strokeColor = Qt::black;
    QColor fillColor = QColor(120, 190, 255, 110);
    int penWidth = 2;
};

bool operator==(const ShapeStyle& lhs, const ShapeStyle& rhs);

enum class ShapeKind {
    Line,
    Polyline,
    Ellipse,
    Rectangle,
    Polygon
};

enum class ToolType {
    Select,
    Line,
    Polyline,
    Ellipse,
    Rectangle,
    Polygon
};

class Shape {
public:
    explicit Shape(const ShapeStyle& style = ShapeStyle());
    virtual ~Shape() = default;

    virtual ShapeKind kind() const = 0;
    virtual QString displayName() const = 0;
    virtual std::unique_ptr<Shape> clone() const = 0;
    virtual QPainterPath localPath() const = 0;
    virtual QRectF localGeometryBounds() const = 0;

    QString id() const;
    void regenerateId();

    ShapeStyle style() const;
    void setStyle(const ShapeStyle& style);

    QPointF position() const;
    void setPosition(const QPointF& position);
    void moveBy(const QPointF& delta);

    qreal rotation() const;
    void setRotation(qreal degrees);
    void rotateBy(qreal deltaDegrees);

    qreal scaleX() const;
    qreal scaleY() const;
    void setScale(qreal sx, qreal sy);

protected:
    QString m_id;
    QPointF m_position;
    qreal m_rotation = 0.0;
    qreal m_scaleX = 1.0;
    qreal m_scaleY = 1.0;
    ShapeStyle m_style;
};

class LineShape final : public Shape {
public:
    LineShape(const QPointF& startScene, const QPointF& endScene, const ShapeStyle& style);

    ShapeKind kind() const override;
    QString displayName() const override;
    std::unique_ptr<Shape> clone() const override;
    QPainterPath localPath() const override;
    QRectF localGeometryBounds() const override;

private:
    QPointF m_startLocal;
    QPointF m_endLocal;
};

class PolylineShape final : public Shape {
public:
    PolylineShape(const QVector<QPointF>& scenePoints, const ShapeStyle& style);

    ShapeKind kind() const override;
    QString displayName() const override;
    std::unique_ptr<Shape> clone() const override;
    QPainterPath localPath() const override;
    QRectF localGeometryBounds() const override;

private:
    QVector<QPointF> m_pointsLocal;
};

class PolygonShape final : public Shape {
public:
    PolygonShape(const QVector<QPointF>& scenePoints, const ShapeStyle& style);

    ShapeKind kind() const override;
    QString displayName() const override;
    std::unique_ptr<Shape> clone() const override;
    QPainterPath localPath() const override;
    QRectF localGeometryBounds() const override;

private:
    QVector<QPointF> m_pointsLocal;
};

class RectangleShape final : public Shape {
public:
    RectangleShape(const QRectF& sceneRect, const ShapeStyle& style);

    ShapeKind kind() const override;
    QString displayName() const override;
    std::unique_ptr<Shape> clone() const override;
    QPainterPath localPath() const override;
    QRectF localGeometryBounds() const override;

private:
    QRectF m_localRect;
};

class EllipseShape final : public Shape {
public:
    EllipseShape(const QRectF& sceneRect, const ShapeStyle& style);

    ShapeKind kind() const override;
    QString displayName() const override;
    std::unique_ptr<Shape> clone() const override;
    QPainterPath localPath() const override;
    QRectF localGeometryBounds() const override;

private:
    QRectF m_localRect;
};

struct LayerData {
    QString id;
    QString name;
    std::vector<std::unique_ptr<Shape>> shapes;

    LayerData();
    explicit LayerData(const QString& layerName);
    LayerData(const LayerData& other);
    LayerData& operator=(const LayerData& other);
    LayerData(LayerData&&) noexcept = default;
    LayerData& operator=(LayerData&&) noexcept = default;
};

struct DocumentState {
    QVector<LayerData> layers;
    QString activeLayerId;
    QSet<QString> selectedIds;
};

QTransform shapeTransform(const Shape& shape);
QPainterPath shapePath(const Shape& shape);
QPainterPath shapeStrokePath(const Shape& shape, qreal extraPadding = 6.0);
QRectF shapeBounds(const Shape& shape);
bool shapeContains(const Shape& shape, const QPointF& scenePoint);
bool shapeSupportsFill(ShapeKind kind);
QString toolDisplayName(ToolType tool);
QString shapeDisplayName(ShapeKind kind);
std::unique_ptr<Shape> createDragShape(ToolType tool, const QPointF& start, const QPointF& end, const ShapeStyle& style);
std::unique_ptr<Shape> createPointShape(ToolType tool, const QVector<QPointF>& points, const ShapeStyle& style);
QSizeF effectiveShapeSize(const Shape& shape);

#endif // SHAPE_H
