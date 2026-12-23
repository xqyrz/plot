//
// Created by 25137 on 25-9-27.
//

#ifndef PLOTCUSTOM_H
#define PLOTCUSTOM_H

#include <qcustomplot/qcustomplot.h>
#include "plotmodel.h"
#include "plotrefs.h"
class QTimer;
class PlotCustom:public QCustomPlot{
    Q_OBJECT
public:
    explicit PlotCustom(QWidget *parent = nullptr);
    void resetUI( PlotModel* model=nullptr);
    void clear();
    int getPlotType()const{ return plotType; }

    // 参考线/标签配置接口
    void setRefsVisible(bool labels, bool vertical, bool horizontal);
    bool refLabelsVisible() const;
    bool refVerticalVisible() const;
    bool refHorizontalVisible() const;
    void setVerticalRefs(double x1, double x2);
    void setHorizontalRefs(double y1, double y2);
    void resetRefs();
    double verticalRefDelta() const;
    double horizontalRefDelta() const;
    void setDxLimit(double limit);
    void setDyLimit(double limit);
    double dxLimit() const;
    double dyLimit() const;
signals:
    void pressedPlot( int type,const QCPLayerable * item);
    void clearSignalRequested(const QCPGraph* graph);
    void deleteSignalRequested(const QCPGraph* graph);
    void currentSignalChanged(uint64_t id);
public slots:
    void enupRang(){upRang = true;};
    void setPlotType(int type);
    void setCurrentPlot(int type, const QCPLayerable *item);
    void selectSignal(uint64_t id);
    void setXInterval(int interval){
        xInterval = interval;
    }
    void setXCheckBox(bool flag);
private slots:
    void setTicks();
    void _resizeEvent();
    void _replot();
protected:
    void resizeEvent(QResizeEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;//右键菜单
    void mousePressEvent(QMouseEvent* event) override;//鼠标按下
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent* event)override;
    void leaveEvent(QEvent* event) override;
private:
    void _initUI();
    void _initAxis(QCPAxisRect*,QCPAxis *horizontal, QCPAxis *vertical);
    void _initQCPGraph(QCPAxisRect*,QCPGraph *,QColor color);
    void _resetUI();
    QCPGraph* graphAt(const QPoint& pos, double tolerance = 0.0) const;
    void _updateRangeWithPadding();
    void _updateLabels();
    void _applyLabel(QCPItemTracer* tracer, QCPItemText* label,
                     double key, double value, bool visible);
    void _showHoverLabel(QCPGraph* graph, double key, double value);
    void _initRefsFromData(bool force = false);
    void _updateLabelsForDrag(PLOT::Refs::Line line, double coord);
    static bool _findNearestByKey(QCPGraph* graph, double key, double* outKey, double* outValue);
    static bool _findNearestByValue(QCPGraph* graph, double value, double* outKey, double* outValue);
    QCPGraph* _oneXoneY();
    QCPGraph* _oneXmoreY();
    QCPGraph* _moreXmoreY();

private:
   QTimer* _updateTimer;
    QTimer* _resetUITimer;
    bool _updateTimerEn;
    PlotModel* _model{nullptr};
    PLOT::Refs* m_refs{nullptr};
    PLOT::Refs::Line m_dragLine{PLOT::Refs::Line::None};
    PLOT::Refs::Line m_labelAnchor{PLOT::Refs::Line::None};
    QCPAxisRect* m_dragRect{nullptr};
    int plotType{0};
    QMap<QCPItemTracer*,QCPItemText*> _tracerMap;
    int xInterval{100};
    bool upRang = false;
    bool _xCheckBox{true};
    QCPGraph* _hoverGraph{nullptr};   // 非采样区间模式下当前悬停标签所属曲线
    QPointer<QCPGraph> m_currentGraph; // 当前选中的信号曲线
private:
    // Q_PROPERTY(int getPlotType READ plotType WRITE setPlotType)
};



#endif //PLOTCUSTOM_H
