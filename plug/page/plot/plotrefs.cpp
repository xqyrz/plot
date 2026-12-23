//
// 参考线管理模块实现
//

#include "plotrefs.h"
#include "plotcommon.h"
#include <QSettings>

namespace PLOT {

Refs::Refs(QCustomPlot* plot, QObject* parent)
    : QObject(parent), m_plot(plot)
{
    QSettings settings(PLOT_COMPANY, PLOT_PRODUCT);
    m_labelsVisible = settings.value("Plot/refs/labels", true).toBool();
    m_verticalVisible = settings.value("Plot/refs/vertical", true).toBool();
    m_horizontalVisible = settings.value("Plot/refs/horizontal", true).toBool();
    m_dxLimit = settings.value("Plot/refs/dxLimit", 0.0).toDouble();
    m_dyLimit = settings.value("Plot/refs/dyLimit", 0.0).toDouble();
}

Refs::~Refs()
{
    clearItems();
}

void Refs::saveConfig() const
{
    QSettings settings(PLOT_COMPANY, PLOT_PRODUCT);
    settings.setValue("Plot/refs/labels", m_labelsVisible);
    settings.setValue("Plot/refs/vertical", m_verticalVisible);
    settings.setValue("Plot/refs/horizontal", m_horizontalVisible);
    settings.setValue("Plot/refs/dxLimit", m_dxLimit);
    settings.setValue("Plot/refs/dyLimit", m_dyLimit);
}

void Refs::setLabelsVisible(bool visible)
{
    if (m_labelsVisible == visible) return;
    m_labelsVisible = visible;
    applyVisibility();
    saveConfig();
    emit visibilityChanged();
}

void Refs::setVerticalVisible(bool visible)
{
    if (m_verticalVisible == visible) return;
    m_verticalVisible = visible;
    applyVisibility();
    saveConfig();
    emit visibilityChanged();
}

void Refs::setHorizontalVisible(bool visible)
{
    if (m_horizontalVisible == visible) return;
    m_horizontalVisible = visible;
    applyVisibility();
    saveConfig();
    emit visibilityChanged();
}

void Refs::setDxLimit(double limit)
{
    m_dxLimit = qMax(0.0, limit);
    if (m_dxLimit > 0.0 && m_initialized) {
        setVertical(m_v1, m_v1 + m_dxLimit);
    }
    saveConfig();
    emit coordsChanged();
}

void Refs::setDyLimit(double limit)
{
    m_dyLimit = qMax(0.0, limit);
    if (m_dyLimit > 0.0 && m_initialized) {
        setHorizontal(m_h1, m_h1 + m_dyLimit);
    }
    saveConfig();
    emit coordsChanged();
}

void Refs::clearItems()
{
    // 直线与文本由 QCustomPlot 的 item 列表负责释放，这里只清空登记
    m_items.clear();
}

QCPItemStraightLine* Refs::createLine(QCPAxisRect* rect, QCPAxis* xAxis,
                                      QCPAxis* yAxis, const QColor& color,
                                      Qt::PenStyle style)
{
    auto* line = new QCPItemStraightLine(m_plot);
    // 关键：显式绑定到本轴矩形的坐标轴，避免多图表模式下使用已销毁的默认轴
    line->point1->setAxes(xAxis, yAxis);
    line->point2->setAxes(xAxis, yAxis);
    line->setClipAxisRect(rect);
    line->setPen(QPen(color, 1.5, style));
    line->setSelectedPen(QPen(color, 3, style));
    line->setSelectable(true);
    return line;
}

QCPItemText* Refs::createDeltaText(QCPAxisRect* rect, QCPAxis* xAxis,
                                   QCPAxis* yAxis, const QColor& color)
{
    auto* text = new QCPItemText(m_plot);
    text->position->setType(QCPItemPosition::ptPlotCoords);
    text->position->setAxes(xAxis, yAxis);
    text->setClipAxisRect(rect);
    text->setFont(QFont("Segoe UI", 8));
    text->setColor(color);
    text->setBrush(QBrush(QColor(255, 255, 255, 190)));
    text->setPen(QPen(QColor(180, 180, 180)));
    text->setPadding(QMargins(3, 1, 3, 1));
    text->setSelectable(false);
    return text;
}

void Refs::rebuild(const QList<QCPAxisRect*>& rects)
{
    clearItems();
    for (QCPAxisRect* rect : rects) {
        if (!rect) continue;
        QCPAxis* xAxis = rect->axis(QCPAxis::atBottom);
        QCPAxis* yAxis = rect->axis(QCPAxis::atLeft);
        if (!xAxis || !yAxis) continue;

        RectItems ri;
        ri.rect = rect;
        ri.xAxis = xAxis;
        ri.yAxis = yAxis;
        ri.hYAxis = yAxis;
        // 竖直参考线与水平参考线统一为虚线
        ri.v1 = createLine(rect, xAxis, yAxis, QColor("#e6194b"), Qt::DashLine);
        ri.v2 = createLine(rect, xAxis, yAxis, QColor("#3cb44b"), Qt::DashLine);
        ri.h1 = createLine(rect, xAxis, yAxis, QColor("#4363d8"), Qt::DashLine);
        ri.h2 = createLine(rect, xAxis, yAxis, QColor("#f58231"), Qt::DashLine);
        ri.dtText = createDeltaText(rect, xAxis, yAxis, QColor("#b01830"));
        ri.dyText = createDeltaText(rect, xAxis, yAxis, QColor("#2740a0"));
        m_items.append(ri);
    }
    // 多图表模式下默认吸附到第一个区域，直到用户点击切换当前信号
    bool activeValid = false;
    for (const RectItems& ri : m_items) {
        if (ri.rect == m_activeRect) { activeValid = true; break; }
    }
    if (!activeValid) {
        m_activeRect = m_items.isEmpty() ? nullptr : m_items.first().rect.data();
    }
    syncCoords();
    applyVisibility();
}

void Refs::setActiveRect(QCPAxisRect* rect)
{
    if (m_activeRect == rect) return;
    m_activeRect = rect;
    applyVisibility();
}

void Refs::setHorizontalAxis(QCPAxisRect* rect, QCPAxis* yAxis)
{
    if (!rect || !yAxis) return;
    for (RectItems& ri : m_items) {
        if (ri.rect != rect) continue;
        ri.hYAxis = yAxis;
        if (ri.h1) {
            ri.h1->point1->setAxes(ri.xAxis, yAxis);
            ri.h1->point2->setAxes(ri.xAxis, yAxis);
        }
        if (ri.h2) {
            ri.h2->point1->setAxes(ri.xAxis, yAxis);
            ri.h2->point2->setAxes(ri.xAxis, yAxis);
        }
        if (ri.dyText) {
            ri.dyText->position->setAxes(ri.xAxis, yAxis);
        }
        updateTexts();
        break;
    }
}

void Refs::syncCoords()
{
    for (const RectItems& ri : m_items) {
        if (ri.v1) {
            ri.v1->point1->setCoords(m_v1, 0);
            ri.v1->point2->setCoords(m_v1, 1);
        }
        if (ri.v2) {
            ri.v2->point1->setCoords(m_v2, 0);
            ri.v2->point2->setCoords(m_v2, 1);
        }
        if (ri.h1) {
            ri.h1->point1->setCoords(0, m_h1);
            ri.h1->point2->setCoords(1, m_h1);
        }
        if (ri.h2) {
            ri.h2->point1->setCoords(0, m_h2);
            ri.h2->point2->setCoords(1, m_h2);
        }
    }
    updateTexts();
}

void Refs::updateTexts()
{
    const bool showV = m_verticalVisible && m_initialized;
    const bool showH = m_horizontalVisible && m_initialized;
    const bool multiRect = m_items.size() > 1;
    for (const RectItems& ri : m_items) {
        if (!ri.xAxis || !ri.yAxis) continue;
        const bool hHere = !multiRect || !m_activeRect || ri.rect == m_activeRect;
        if (ri.dtText) {
            ri.dtText->setVisible(showV);
            if (showV) {
                const double midX = (m_v1 + m_v2) * 0.5;
                const double topY = ri.yAxis->range().upper;
                ri.dtText->position->setCoords(midX, topY);
                ri.dtText->setPositionAlignment(Qt::AlignHCenter | Qt::AlignBottom);
                ri.dtText->setText(QString("Δt = %1").arg(verticalDelta(), 0, 'f', 2));
            }
        }
        if (ri.dyText) {
            ri.dyText->setVisible(showH && hHere);
            if (showH && hHere) {
                const double leftX = ri.xAxis->range().lower;
                const double midY = (m_h1 + m_h2) * 0.5;
                ri.dyText->position->setCoords(leftX, midY);
                ri.dyText->setPositionAlignment(Qt::AlignLeft | Qt::AlignVCenter);
                ri.dyText->setText(QString("Δy = %1").arg(horizontalDelta(), 0, 'f', 2));
            }
        }
    }
}

void Refs::applyVisibility()
{
    const bool multiRect = m_items.size() > 1;
    for (const RectItems& ri : m_items) {
        const bool hHere = !multiRect || !m_activeRect || ri.rect == m_activeRect;
        if (ri.v1) ri.v1->setVisible(m_verticalVisible);
        if (ri.v2) ri.v2->setVisible(m_verticalVisible);
        if (ri.h1) ri.h1->setVisible(m_horizontalVisible && hHere);
        if (ri.h2) ri.h2->setVisible(m_horizontalVisible && hHere);
    }
    updateTexts();
}

void Refs::setVertical(double x1, double x2)
{
    m_v1 = x1;
    m_v2 = (m_dxLimit > 0.0) ? (x1 + m_dxLimit) : x2;
    m_initialized = true;
    syncCoords();
    emit coordsChanged();
}

void Refs::setHorizontal(double y1, double y2)
{
    m_h1 = y1;
    m_h2 = (m_dyLimit > 0.0) ? (y1 + m_dyLimit) : y2;
    m_initialized = true;
    syncCoords();
    emit coordsChanged();
}

void Refs::resetToRange(const QCPRange& keyRange, const QCPRange& valueRange)
{
    const double kx = keyRange.size() > 0 ? keyRange.size() : 1.0;
    const double ky = valueRange.size() > 0 ? valueRange.size() : 1.0;
    const double midX = (keyRange.lower + keyRange.upper) * 0.5;
    const double midY = (valueRange.lower + valueRange.upper) * 0.5;
    if (m_dxLimit > 0.0) {
        setVertical(midX - m_dxLimit * 0.5, midX + m_dxLimit * 0.5);
    } else {
        setVertical(keyRange.lower + kx * 0.25, keyRange.upper - kx * 0.25);
    }
    if (m_dyLimit > 0.0) {
        setHorizontal(midY - m_dyLimit * 0.5, midY + m_dyLimit * 0.5);
    } else {
        setHorizontal(valueRange.lower + ky * 0.25, valueRange.upper - ky * 0.25);
    }
}

Refs::Line Refs::hitTest(const QPoint& pos, QCPAxisRect** outRect) const
{
    Line best = Line::None;
    double bestDist = 12.0;   // 命中像素容差
    if (outRect) *outRect = nullptr;
    const bool multiRect = m_items.size() > 1;

    for (const RectItems& ri : m_items) {
        if (!ri.rect || !ri.rect->rect().contains(pos)) continue;
        const bool hHere = !multiRect || !m_activeRect || ri.rect == m_activeRect;
        auto check = [&](const QPointer<QCPItemStraightLine>& line, Line kind) {
            if (!line || !line->visible()) return;
            const double d = line->selectTest(pos, false, nullptr);
            if (d >= 0 && d < bestDist) {
                bestDist = d;
                best = kind;
                if (outRect) *outRect = ri.rect.data();
            }
        };
        if (m_verticalVisible) {
            check(ri.v1, Line::V1);
            check(ri.v2, Line::V2);
        }
        if (m_horizontalVisible && hHere) {
            check(ri.h1, Line::H1);
            check(ri.h2, Line::H2);
        }
    }
    return best;
}

void Refs::setDragged(Line line, double coord, QCPAxisRect* rect)
{
    Q_UNUSED(rect);
    switch (line) {
        case Line::V1:
            m_v1 = coord;
            if (m_dxLimit > 0.0) m_v2 = coord + m_dxLimit;
            break;
        case Line::V2:
            m_v2 = coord;
            if (m_dxLimit > 0.0) m_v1 = coord - m_dxLimit;
            break;
        case Line::H1:
            m_h1 = coord;
            if (m_dyLimit > 0.0) m_h2 = coord + m_dyLimit;
            break;
        case Line::H2:
            m_h2 = coord;
            if (m_dyLimit > 0.0) m_h1 = coord - m_dyLimit;
            break;
        default: return;
    }
    m_initialized = true;
    syncCoords();
    emit coordsChanged();
}

} // namespace PLOT
