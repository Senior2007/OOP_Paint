#include "shape_registry.h"

#include <QFileInfo>
#include <QPolygonF>

namespace {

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

class LineDefinition final : public IShapeDefinition {
public:
    QString typeId() const override { return QStringLiteral("builtin.line"); }
    QString displayName() const override { return QStringLiteral("Отрезок"); }
    ShapeCreationMode creationMode() const override { return ShapeCreationMode::Drag; }
    int minimumPointCount() const override { return 2; }
    bool supportsFill() const override { return false; }

    ShapeSeed createFromDrag(const QPointF& start, const QPointF& end) const override {
        ShapeSeed seed;
        seed.position = (start + end) / 2.0;
        seed.geometry["points"] = pointsToJson({start - seed.position, end - seed.position});
        return seed;
    }

    ShapeSeed createFromPoints(const QVector<QPointF>&) const override {
        return {};
    }

    bool isGeometryValid(const QJsonObject& geometry) const override {
        return pointsFromJson(geometry.value("points")).size() == 2;
    }

    QPainterPath localPath(const QJsonObject& geometry) const override {
        const QVector<QPointF> points = pointsFromJson(geometry.value("points"));
        QPainterPath path;
        if (points.size() == 2) {
            path.moveTo(points[0]);
            path.lineTo(points[1]);
        }
        return path;
    }
};

class PolylineDefinition final : public IShapeDefinition {
public:
    QString typeId() const override { return QStringLiteral("builtin.polyline"); }
    QString displayName() const override { return QStringLiteral("Ломаная"); }
    ShapeCreationMode creationMode() const override { return ShapeCreationMode::Points; }
    int minimumPointCount() const override { return 2; }
    bool supportsFill() const override { return false; }

    ShapeSeed createFromDrag(const QPointF&, const QPointF&) const override { return {}; }

    ShapeSeed createFromPoints(const QVector<QPointF>& points) const override {
        if (points.size() < minimumPointCount()) {
            return {};
        }
        ShapeSeed seed;
        seed.position = centerForPoints(points);
        seed.geometry["points"] = pointsToJson(toLocalPoints(points, seed.position));
        return seed;
    }

    bool isGeometryValid(const QJsonObject& geometry) const override {
        return pointsFromJson(geometry.value("points")).size() >= minimumPointCount();
    }

    QPainterPath localPath(const QJsonObject& geometry) const override {
        const QVector<QPointF> points = pointsFromJson(geometry.value("points"));
        QPainterPath path;
        if (points.isEmpty()) {
            return path;
        }
        path.moveTo(points.first());
        for (int index = 1; index < points.size(); ++index) {
            path.lineTo(points[index]);
        }
        return path;
    }
};

class PolygonDefinition final : public IShapeDefinition {
public:
    QString typeId() const override { return QStringLiteral("builtin.polygon"); }
    QString displayName() const override { return QStringLiteral("Многоугольник"); }
    ShapeCreationMode creationMode() const override { return ShapeCreationMode::Points; }
    int minimumPointCount() const override { return 3; }
    bool supportsFill() const override { return true; }

    ShapeSeed createFromDrag(const QPointF&, const QPointF&) const override { return {}; }

    ShapeSeed createFromPoints(const QVector<QPointF>& points) const override {
        if (points.size() < minimumPointCount()) {
            return {};
        }
        ShapeSeed seed;
        seed.position = centerForPoints(points);
        seed.geometry["points"] = pointsToJson(toLocalPoints(points, seed.position));
        return seed;
    }

    bool isGeometryValid(const QJsonObject& geometry) const override {
        return pointsFromJson(geometry.value("points")).size() >= minimumPointCount();
    }

    QPainterPath localPath(const QJsonObject& geometry) const override {
        const QVector<QPointF> points = pointsFromJson(geometry.value("points"));
        QPainterPath path;
        if (points.isEmpty()) {
            return path;
        }
        path.addPolygon(QPolygonF(points));
        path.closeSubpath();
        return path;
    }
};

class RectangleDefinition final : public IShapeDefinition {
public:
    QString typeId() const override { return QStringLiteral("builtin.rectangle"); }
    QString displayName() const override { return QStringLiteral("Прямоугольник"); }
    ShapeCreationMode creationMode() const override { return ShapeCreationMode::Drag; }
    int minimumPointCount() const override { return 2; }
    bool supportsFill() const override { return true; }

    ShapeSeed createFromDrag(const QPointF& start, const QPointF& end) const override {
        ShapeSeed seed;
        seed.geometry["rect"] = rectToJson(localRectFromSceneRect(QRectF(start, end), &seed.position));
        return seed;
    }

    ShapeSeed createFromPoints(const QVector<QPointF>&) const override { return {}; }

    bool isGeometryValid(const QJsonObject& geometry) const override {
        return !rectFromJson(geometry.value("rect")).isNull();
    }

    QPainterPath localPath(const QJsonObject& geometry) const override {
        QPainterPath path;
        path.addRect(rectFromJson(geometry.value("rect")).normalized());
        return path;
    }
};

class EllipseDefinition final : public IShapeDefinition {
public:
    QString typeId() const override { return QStringLiteral("builtin.ellipse"); }
    QString displayName() const override { return QStringLiteral("Эллипс"); }
    ShapeCreationMode creationMode() const override { return ShapeCreationMode::Drag; }
    int minimumPointCount() const override { return 2; }
    bool supportsFill() const override { return true; }

    ShapeSeed createFromDrag(const QPointF& start, const QPointF& end) const override {
        ShapeSeed seed;
        seed.geometry["rect"] = rectToJson(localRectFromSceneRect(QRectF(start, end), &seed.position));
        return seed;
    }

    ShapeSeed createFromPoints(const QVector<QPointF>&) const override { return {}; }

    bool isGeometryValid(const QJsonObject& geometry) const override {
        return !rectFromJson(geometry.value("rect")).isNull();
    }

    QPainterPath localPath(const QJsonObject& geometry) const override {
        QPainterPath path;
        path.addEllipse(rectFromJson(geometry.value("rect")).normalized());
        return path;
    }
};

} // namespace

ShapeRegistry::ShapeRegistry(QObject* parent)
    : QObject(parent) {
    registerBuiltins();
}

QList<const IShapeDefinition*> ShapeRegistry::definitions() const {
    return m_definitionsInOrder;
}

const IShapeDefinition* ShapeRegistry::definition(const QString& typeId) const {
    return m_definitionsById.value(typeId, nullptr);
}

bool ShapeRegistry::loadPlugin(const QString& filePath, QString* errorMessage) {
    const QString canonicalPath = QFileInfo(filePath).canonicalFilePath();
    if (canonicalPath.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Файл плагина не найден.");
        }
        return false;
    }

    if (m_loadedPluginPaths.contains(canonicalPath)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Этот плагин уже загружен.");
        }
        return false;
    }

    auto loader = std::make_unique<QPluginLoader>(canonicalPath);
    QObject* instance = loader->instance();
    if (!instance) {
        if (errorMessage) {
            *errorMessage = loader->errorString();
        }
        return false;
    }

    IShapeDefinition* definitionInterface = qobject_cast<IShapeDefinition*>(instance);
    if (!definitionInterface) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Выбранный модуль не реализует интерфейс фигуры.");
        }
        loader->unload();
        return false;
    }

    if (!registerPluginDefinition(definitionInterface, errorMessage)) {
        loader->unload();
        return false;
    }

    m_loadedPluginPaths.append(canonicalPath);
    m_pluginLoaders.push_back(std::move(loader));
    emit definitionsChanged();
    return true;
}

QStringList ShapeRegistry::loadedPluginPaths() const {
    return m_loadedPluginPaths;
}

bool ShapeRegistry::registerBuiltin(std::unique_ptr<IShapeDefinition> definitionObject, QString* errorMessage) {
    if (!definitionObject) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Пустое описание фигуры.");
        }
        return false;
    }

    const QString type = definitionObject->typeId();
    if (type.isEmpty() || m_definitionsById.contains(type)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Тип фигуры уже зарегистрирован: %1").arg(type);
        }
        return false;
    }

    const IShapeDefinition* rawPointer = definitionObject.get();
    m_builtinDefinitions.push_back(std::move(definitionObject));
    m_definitionsInOrder.append(rawPointer);
    m_definitionsById.insert(type, rawPointer);
    return true;
}

bool ShapeRegistry::registerPluginDefinition(const IShapeDefinition* definitionObject, QString* errorMessage) {
    if (!definitionObject) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Плагин не вернул описание фигуры.");
        }
        return false;
    }

    const QString type = definitionObject->typeId();
    if (type.isEmpty() || m_definitionsById.contains(type)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Тип фигуры уже зарегистрирован: %1").arg(type);
        }
        return false;
    }

    m_definitionsInOrder.append(definitionObject);
    m_definitionsById.insert(type, definitionObject);
    return true;
}

void ShapeRegistry::registerBuiltins() {
    registerBuiltin(std::make_unique<LineDefinition>());
    registerBuiltin(std::make_unique<PolylineDefinition>());
    registerBuiltin(std::make_unique<EllipseDefinition>());
    registerBuiltin(std::make_unique<RectangleDefinition>());
    registerBuiltin(std::make_unique<PolygonDefinition>());
}
