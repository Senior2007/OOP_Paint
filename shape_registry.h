#ifndef SHAPE_REGISTRY_H
#define SHAPE_REGISTRY_H

#include <QObject>
#include <QPluginLoader>
#include <QStringList>

#include "shape.h"

#include <memory>
#include <vector>

class ShapeRegistry : public QObject {
    Q_OBJECT

public:
    explicit ShapeRegistry(QObject* parent = nullptr);

    QList<const IShapeDefinition*> definitions() const;
    const IShapeDefinition* definition(const QString& typeId) const;
    bool loadPlugin(const QString& filePath, QString* errorMessage = nullptr);
    QStringList loadedPluginPaths() const;

signals:
    void definitionsChanged();

private:
    bool registerBuiltin(std::unique_ptr<IShapeDefinition> definition, QString* errorMessage = nullptr);
    bool registerPluginDefinition(const IShapeDefinition* definition, QString* errorMessage = nullptr);
    void registerBuiltins();

    QList<const IShapeDefinition*> m_definitionsInOrder;
    QHash<QString, const IShapeDefinition*> m_definitionsById;
    std::vector<std::unique_ptr<IShapeDefinition>> m_builtinDefinitions;
    std::vector<std::unique_ptr<QPluginLoader>> m_pluginLoaders;
    QStringList m_loadedPluginPaths;
};

#endif // SHAPE_REGISTRY_H
