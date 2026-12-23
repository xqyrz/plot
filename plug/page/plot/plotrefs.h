//
// 参考线管理模块：为每个轴矩形独立建立可拖动的竖直/水平参考线及差值标签，
// 与曲线标签逻辑解耦；支持显示/隐藏配置与位置持久化。
//

#ifndef PLOT_PLOTREFS_H
#define PLOT_PLOTREFS_H

#include <QObject>
#include <QPointer>
#include <QVector>
#include <QColor>
#include "qcustomplot/qcustomplot.h"

namespace PLOT {

class Refs : public QObject {
    Q_OBJECT
public:
    enum class Line { None, V1, V2, H1, H2 };
    Q_ENUM(Line)

    explicit Refs(QCustomPlot* plot, QObject* parent = nullptr);
    ~Refs() override;

    bool labelsVisible() const { return m_labelsVisible; }
    bool verticalVisible() const { return m_verticalVisible; }
    bool horizontalVisible() const { return m_horizontalVisible; }
    void setLabelsVisible(bool visible);
    void setVerticalVisible(bool visible);
    void setHorizontalVisible(bool visible);

    bool isInitialized() const { return m_initialized; }
    double v1() const { return m_v1; }
    double v2() const { return m_v2; }
    double h1() const { return m_h1; }
    double h2() const { return m_h2; }
    double verticalDelta() const { return qAbs(m_v2 - m_v1); }
    double horizontalDelta() const { return qAbs(m_h2 - m_h1); }
    void setVertical(double x1, double x2);
    void setHorizontal(double y1, double y2);
    void resetToRange(const QCPRange& keyRange, const QCPRange& valueRange);

    // 间距限制（dx / dy）：>0 时拖动一根参考线，另一根按固定间距联动；0 表示不限制
    double dxLimit() const { return m_dxLimit; }
    double dyLimit() const { return m_dyLimit; }
    void setDxLimit(double limit);
    void setDyLimit(double limit);

    // 当前信号所在区域/纵轴：水平参考线吸附到该信号对应的图表与纵轴
    void setActiveRect(QCPAxisRect* rect);
    QCPAxisRect* activeRect() const { return m_activeRect.data(); }
    void setHorizontalAxis(QCPAxisRect* rect, QCPAxis* yAxis);

    // 按当前轴矩形集合重建参考线（每个区域各自绑定坐标轴，解决多图表映射异常）
    void rebuild(const QList<QCPAxisRect*>& rects);
    // 命中测试：返回鼠标处的参考线及其所属轴矩形
    Line hitTest(const QPoint& pos, QCPAxisRect** outRect = nullptr) const;
    // 拖拽更新共享坐标并同步所有轴矩形
    void setDragged(Line line, double coord, QCPAxisRect* rect);
    void updateTexts();
    void applyVisibility();

    static bool isVertical(Line line) { return line == Line::V1 || line == Line::V2; }

signals:
    void visibilityChanged();
    void coordsChanged();

private:
    struct RectItems {
        QPointer<QCPAxisRect> rect;
        QPointer<QCPAxis> xAxis;
        QPointer<QCPAxis> yAxis;
        QPointer<QCPAxis> hYAxis;     // 水平参考线当前吸附的纵轴
        QPointer<QCPItemStraightLine> v1;
        QPointer<QCPItemStraightLine> v2;
        QPointer<QCPItemStraightLine> h1;
        QPointer<QCPItemStraightLine> h2;
        QPointer<QCPItemText> dtText;
        QPointer<QCPItemText> dyText;
    };

    void clearItems();
    QCPItemStraightLine* createLine(QCPAxisRect* rect, QCPAxis* xAxis, QCPAxis* yAxis,
                                    const QColor& color, Qt::PenStyle style);
    QCPItemText* createDeltaText(QCPAxisRect* rect, QCPAxis* xAxis, QCPAxis* yAxis,
                                 const QColor& color);
    void syncCoords();
    void saveConfig() const;

    QCustomPlot* m_plot;
    QVector<RectItems> m_items;
    bool m_labelsVisible = true;
    bool m_verticalVisible = true;
    bool m_horizontalVisible = true;
    double m_v1 = 0.0, m_v2 = 0.0, m_h1 = 0.0, m_h2 = 0.0;
    double m_dxLimit = 0.0, m_dyLimit = 0.0;
    bool m_initialized = false;
    QPointer<QCPAxisRect> m_activeRect;
};

} // namespace PLOT

#endif // PLOT_PLOTREFS_H
