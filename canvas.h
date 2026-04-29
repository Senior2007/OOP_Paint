#ifndef CANVAS_H
#define CANVAS_H

#include <QWidget>

#include "shape.h"

class Canvas : public QWidget {
    Q_OBJECT

public:
    explicit Canvas(QWidget* parent = nullptr);

    const QVector<LayerData>& layers() const;
    QString activeLayerId() const;
    int selectedCount() const;
    const Shape* primarySelectedShape() const;
    ShapeStyle currentStyle() const;
    ToolType tool() const;
    bool canUndo() const;
    bool canRedo() const;

public slots:
    void setTool(ToolType tool);
    void setStrokeColor(const QColor& color);
    void setFillColor(const QColor& color);
    void setPenWidth(int width);
    void setSelectionScale(qreal sx, qreal sy);
    void setSelectionRotation(qreal degrees);
    void rotateSelectionBy(qreal deltaDegrees);
    void moveSelectionBy(int dx, int dy);
    void deleteSelection();
    void copySelection();
    void clearAll();
    void undo();
    void redo();
    void addLayer();
    void removeActiveLayer();
    void moveActiveLayerUp();
    void moveActiveLayerDown();
    void setActiveLayerById(const QString& layerId);
    void moveSelectionToActiveLayer();

signals:
    void documentStateChanged();
    void selectionStateChanged();
    void historyStateChanged(bool canUndo, bool canRedo);
    void activeToolChanged(ToolType tool);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    enum class DragMode {
        None,
        DrawingDrag,
        MovingSelection,
        RubberBand
    };

    void initializeDocument();
    void sanitizeDocument();
    QString createLayerName();
    LayerData* activeLayer();
    const LayerData* activeLayer() const;
    int activeLayerIndex() const;
    Shape* findShapeById(const QString& id);
    const Shape* findShapeById(const QString& id) const;
    Shape* topShapeAt(const QPointF& scenePoint) const;
    QVector<Shape*> selectedShapes();
    QVector<const Shape*> selectedShapes() const;
    QRectF selectionBounds() const;
    void setSelection(const QSet<QString>& ids);
    void selectOnly(const QString& id);
    void clearSelection();
    void pushUndoState(const DocumentState& before);
    void emitHistorySignals();
    void emitDocumentSignals();
    void emitSelectionSignals();
    void cancelDraft();
    void finishPointDraft();
    void moveSelectedByInternal(const QPointF& delta);

    DocumentState m_document;
    QVector<DocumentState> m_undoStack;
    QVector<DocumentState> m_redoStack;
    ToolType m_tool = ToolType::Select;
    ShapeStyle m_currentStyle;
    DragMode m_dragMode = DragMode::None;
    QPointF m_dragStartScene;
    QPointF m_lastScenePos;
    QPointF m_previewScenePos;
    QRectF m_rubberBandRect;
    QVector<QPointF> m_draftPoints;
    DocumentState m_pendingDocument;
    bool m_hasPendingDocument = false;
    bool m_interactionChanged = false;
    int m_nextLayerNumber = 1;
};

#endif // CANVAS_H
