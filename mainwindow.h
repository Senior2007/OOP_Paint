#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QSpinBox>

#include "canvas.h"
#include "shape_registry.h"

class QComboBox;
class QDoubleSpinBox;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void chooseStrokeColor();
    void chooseFillColor();
    void loadDocument();
    void saveDocument();
    void loadPlugin();
    void refreshUi();
    void onLayerSelectionChanged();
    void onToolSelectionChanged(int index);
    void refreshToolSelector();

private:
    QWidget* buildSidebar();
    QWidget* buildToolGroup();
    QWidget* buildStyleGroup();
    QWidget* buildTransformGroup();
    QWidget* buildMovementGroup();
    QWidget* buildLayersGroup();
    QWidget* buildActionsGroup();
    void buildToolbar();
    void connectSignals();
    void updateColorButton(QPushButton* button, const QColor& color);
    void refreshLayersList();
    void refreshSelectionControls();

    ShapeRegistry* m_registry = nullptr;
    Canvas* m_canvas = nullptr;
    QComboBox* m_toolCombo = nullptr;
    QListWidget* m_layersList = nullptr;
    QPushButton* m_strokeColorButton = nullptr;
    QPushButton* m_fillColorButton = nullptr;
    QSpinBox* m_penWidthSpin = nullptr;
    QDoubleSpinBox* m_scaleXSpin = nullptr;
    QDoubleSpinBox* m_scaleYSpin = nullptr;
    QSpinBox* m_rotationSpin = nullptr;
    QPushButton* m_rotateLeftButton = nullptr;
    QPushButton* m_rotateRightButton = nullptr;
    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;
    bool m_isRefreshingUi = false;
};

#endif // MAINWINDOW_H
