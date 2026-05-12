#ifndef SHAPE_H
#define SHAPE_H

#include <QColor>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QTransform>
#include <QVector>

struct ShapeStyle {
    QColor strokeColor = Qt::black;
    QColor fillColor = QColor(120, 190, 255, 110);
    int penWidth = 2;
};

bool operator==(const ShapeStyle& lhs, const ShapeStyle& rhs);

enum class ShapeCreationMode {
    Drag,
    Points
};

struct ShapeSeed {
    QPointF position;
    QJsonObject geometry;
    bool isValid() const;
};

class IShapeDefinition {
public:
    virtual ~IShapeDefinition() = default;

    virtual QString typeId() const = 0;
    virtual QString displayName() const = 0;
    virtual ShapeCreationMode creationMode() const = 0;
    virtual int minimumPointCount() const = 0;
    virtual bool supportsFill() const = 0;
    virtual ShapeSeed createFromDrag(const QPointF& start, const QPointF& end) const = 0;
    virtual ShapeSeed createFromPoints(const QVector<QPointF>& points) const = 0;
    virtual bool isGeometryValid(const QJsonObject& geometry) const = 0;
    virtual QPainterPath localPath(const QJsonObject& geometry) const = 0;
};

#define IShapeDefinition_iid "by.bsuir.codex.lab3.IShapeDefinition/1.0"
Q_DECLARE_INTERFACE(IShapeDefinition, IShapeDefinition_iid)

class Shape {
public:
    QString id;
    QString typeId;
    const IShapeDefinition* definition = nullptr;
    QJsonObject geometry;
    QPointF position;
    qreal rotation = 0.0;
    qreal scaleX = 1.0;
    qreal scaleY = 1.0;
    ShapeStyle style;

    void regenerateId();
    void bindDefinition(const IShapeDefinition* shapeDefinition);
    QString displayName() const;
    bool supportsFill() const;
    bool isValid() const;
    QPainterPath localPath() const;
    QRectF localGeometryBounds() const;
};

struct LayerData {
    QString id;
    QString name;
    QVector<Shape> shapes;
};

struct DocumentState {
    QVector<LayerData> layers;
    QString activeLayerId;
    QSet<QString> selectedIds;
};

QJsonArray pointToJson(const QPointF& point);
QPointF pointFromJson(const QJsonValue& value);
QJsonArray pointsToJson(const QVector<QPointF>& points);
QVector<QPointF> pointsFromJson(const QJsonValue& value);
QJsonArray rectToJson(const QRectF& rect);
QRectF rectFromJson(const QJsonValue& value);
QJsonObject styleToJson(const ShapeStyle& style);
bool styleFromJson(const QJsonObject& object, ShapeStyle* outStyle);
QTransform shapeTransform(const Shape& shape);
QPainterPath shapePath(const Shape& shape);
QPainterPath shapeStrokePath(const Shape& shape, qreal extraPadding = 6.0);
QRectF shapeBounds(const Shape& shape);
bool shapeContains(const Shape& shape, const QPointF& scenePoint);
QSizeF effectiveShapeSize(const Shape& shape);
QString createShapeId();
QString createLayerId();

#endif // SHAPE_H
