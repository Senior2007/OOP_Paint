#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QActionGroup>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QSpinBox>
#include <QToolBar>

#include "canvas.h"

class QDoubleSpinBox;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void chooseStrokeColor();
    void chooseFillColor();
    void refreshUi();
    void onLayerSelectionChanged();
    void setSelectTool();
    void setLineTool();
    void setPolylineTool();
    void setEllipseTool();
    void setRectangleTool();
    void setPolygonTool();

private:
    void buildToolbar();
    QWidget* buildSidebar();
    QWidget* buildStyleGroup();
    QWidget* buildTransformGroup();
    QWidget* buildMovementGroup();
    QWidget* buildLayersGroup();
    QWidget* buildActionsGroup();
    void connectSignals();
    void updateColorButton(QPushButton* button, const QColor& color);
    void refreshLayersList();
    void refreshSelectionControls();

    Canvas* m_canvas = nullptr;
    QActionGroup* m_toolGroup = nullptr;
    QAction* m_selectAction = nullptr;
    QAction* m_lineAction = nullptr;
    QAction* m_polylineAction = nullptr;
    QAction* m_ellipseAction = nullptr;
    QAction* m_rectangleAction = nullptr;
    QAction* m_polygonAction = nullptr;
    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;
    QListWidget* m_layersList = nullptr;
    QPushButton* m_strokeColorButton = nullptr;
    QPushButton* m_fillColorButton = nullptr;
    QSpinBox* m_penWidthSpin = nullptr;
    QDoubleSpinBox* m_scaleXSpin = nullptr;
    QDoubleSpinBox* m_scaleYSpin = nullptr;
    QSpinBox* m_rotationSpin = nullptr;
    QPushButton* m_rotateLeftButton = nullptr;
    QPushButton* m_rotateRightButton = nullptr;
    bool m_isRefreshingUi = false;
};

#endif // MAINWINDOW_H
