#include "../../shape.h"

#include <QPolygonF>
#include <QObject>

namespace {

QRectF localRectFromSceneRect(const QRectF& sceneRect, QPointF* centerOut) {
    const QRectF normalized = sceneRect.normalized();
    const QPointF center = normalized.center();
    if (centerOut) {
        *centerOut = center;
    }
    return QRectF(normalized.topLeft() - center, normalized.size());
}

class TrapezoidPlugin final : public QObject, public IShapeDefinition {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID IShapeDefinition_iid)
    Q_INTERFACES(IShapeDefinition)

public:
    QString typeId() const override { return QStringLiteral("plugin.trapezoid"); }
    QString displayName() const override { return QStringLiteral("Трапеция"); }
    ShapeCreationMode creationMode() const override { return ShapeCreationMode::Drag; }
    int minimumPointCount() const override { return 2; }
    bool supportsFill() const override { return true; }

    ShapeSeed createFromDrag(const QPointF& start, const QPointF& end) const override {
        ShapeSeed seed;
        seed.geometry["rect"] = rectToJson(localRectFromSceneRect(QRectF(start, end), &seed.position));
        return seed;
    }

    ShapeSeed createFromPoints(const QVector<QPointF>&) const override {
        return {};
    }

    bool isGeometryValid(const QJsonObject& geometry) const override {
        const QRectF rect = rectFromJson(geometry.value("rect"));
        return !rect.isNull() && rect.width() > 0.0 && rect.height() > 0.0;
    }

    QPainterPath localPath(const QJsonObject& geometry) const override {
        const QRectF rect = rectFromJson(geometry.value("rect")).normalized();
        QPainterPath path;
        if (rect.isNull()) {
            return path;
        }

        const qreal topInset = rect.width() * 0.2;
        QPolygonF polygon;
        polygon << QPointF(rect.left() + topInset, rect.top())
                << QPointF(rect.right() - topInset, rect.top())
                << QPointF(rect.right(), rect.bottom())
                << QPointF(rect.left(), rect.bottom());
        path.addPolygon(polygon);
        path.closeSubpath();
        return path;
    }
};

} // namespace

#include "trapezoidplugin.moc"
