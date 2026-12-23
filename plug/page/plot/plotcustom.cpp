//
// Created by 25137 on 25-9-27.
//

#include "plotcustom.h"
#include "plotcommon.h"
#include <QApplication>
#include <algorithm>
#include <cmath>
#include <QFileDialog>
#include <QInputDialog>
#include <QMenu>
#include <QTimer>

#ifndef Q_OS_ANDROID
//#include <QOpenGLWidget>
#endif
PlotCustom::PlotCustom(QWidget* parent)
    : QCustomPlot(parent)
      , _updateTimer(new QTimer(this))
      , _resetUITimer(new QTimer(this))
      , m_refs(new PLOT::Refs(this, this))
{

    _initUI();
    _resetUITimer->setSingleShot(true);
    connect(_updateTimer, &QTimer::timeout, this, &PlotCustom::_replot);
    connect(_resetUITimer, &QTimer::timeout, this, &PlotCustom::_resetUI);
    connect(m_refs, &PLOT::Refs::visibilityChanged, this, [this]() {
        _updateLabels();
        replot(QCustomPlot::rpQueuedReplot);
    });
    connect(m_refs, &PLOT::Refs::coordsChanged, this, [this]() {
        replot(QCustomPlot::rpQueuedReplot);
    });

    _updateTimer->start(50);
   // setupPaintBuffers();
}

void PlotCustom::setRefsVisible(bool labels, bool vertical, bool horizontal)
{
    m_refs->setLabelsVisible(labels);
    m_refs->setVerticalVisible(vertical);
    m_refs->setHorizontalVisible(horizontal);
    _updateLabels();
    replot(QCustomPlot::rpQueuedReplot);
}

bool PlotCustom::refLabelsVisible() const { return m_refs->labelsVisible(); }
bool PlotCustom::refVerticalVisible() const { return m_refs->verticalVisible(); }
bool PlotCustom::refHorizontalVisible() const { return m_refs->horizontalVisible(); }
double PlotCustom::verticalRefDelta() const { return m_refs->verticalDelta(); }
double PlotCustom::horizontalRefDelta() const { return m_refs->horizontalDelta(); }
void PlotCustom::setDxLimit(double limit) { m_refs->setDxLimit(limit); }
void PlotCustom::setDyLimit(double limit) { m_refs->setDyLimit(limit); }
double PlotCustom::dxLimit() const { return m_refs->dxLimit(); }
double PlotCustom::dyLimit() const { return m_refs->dyLimit(); }

void PlotCustom::setVerticalRefs(double x1, double x2)
{
    m_refs->setVertical(x1, x2);
    m_labelAnchor = PLOT::Refs::Line::V1;
    _updateLabels();
}

void PlotCustom::setHorizontalRefs(double y1, double y2)
{
    m_refs->setHorizontal(y1, y2);
    _updateLabels();
}

void PlotCustom::resetRefs()
{
    _initRefsFromData(true);
}

void PlotCustom::setXCheckBox(bool flag)
{
    _xCheckBox = flag;
    _hoverGraph = nullptr;
    if (flag) {
        _updateRangeWithPadding();
    }
    _updateLabels();
    replot(QCustomPlot::rpQueuedReplot);
}

void PlotCustom::resetUI(PlotModel* model)
{
    if (model)
    {
        _model = model;
    }
    _resetUITimer->start(1);
}
void PlotCustom::clear()
{

    if (_model) {
        _model->clear();
    }
}

void PlotCustom::setPlotType(int type)
{
    plotType = type;
    _resetUI();
}

void PlotCustom::setCurrentPlot(int type, const QCPLayerable* item)
{
    qDebug() << "setCurrentPlot" << type;
    QCPAxisRect* axisRect = nullptr;
    QCPAxis* _xAxis = nullptr;
    QCPAxis* _yAxis = nullptr;
    QCPGraph* graph = nullptr;

    switch (type)
    {
    case PLOT::ITEM_GRAPH:
        {
            graph = const_cast<QCPGraph*>(qobject_cast<const QCPGraph*>(item));
            if (!graph) break;
            _xAxis = graph->keyAxis();
            _yAxis = graph->valueAxis();
            if (_xAxis && _yAxis) {
                axisRect = _yAxis->axisRect();
            }
        }
        break;
    case PLOT::ITEM_AXIS:
        {
            auto axis = qobject_cast<const QCPAxis*>(item);
            if (axis && axis->axisType() == QCPAxis::atLeft)
            {
                _yAxis = const_cast<QCPAxis*>(axis);
                axisRect = axis->axisRect();
                _xAxis = axisRect->axis(QCPAxis::atBottom);
            }
        }
        break;
    default: break;
    }
    if ((axisRect != nullptr)
        && (_xAxis != nullptr)
        && (_yAxis != nullptr))
    {
        axisRect->setRangeZoomAxes(_xAxis, _yAxis); //设置缩放的绑定轴
        axisRect->setRangeDragAxes(_xAxis, _yAxis); //设置拖拽的绑定轴

        if (plotType == PLOT::TYPE_oneXoneY && graph && _model)
        {
            if (auto plot = _model->getPlot(graph->data())) {
                if (plot->plotData) {
                    _yAxis->setLabelColor(plot->plotData->getColor());
                    _yAxis->setTickLabelColor(plot->plotData->getColor());
                    _yAxis->setLabel(plot->plotData->getName());
                }
            }
        }
    }

    // 当前信号判定：只对真实曲线切换，忽略 tracer/label/axis 等非曲线对象
    if (graph && _model) {
        TreeNode* node = _model->getPlot(graph->data());
        if (node && node->plotData) {
            m_currentGraph = graph;
            const uint64_t id = node->plotData->getId();
            emit currentSignalChanged(id);

            // 水平参考线吸附到当前信号对应的图表与纵轴
            if (QCPAxis* yAxis = graph->valueAxis()) {
                if (QCPAxisRect* rect = yAxis->axisRect()) {
                    m_refs->setActiveRect(rect);
                    m_refs->setHorizontalAxis(rect, yAxis);
                }
            }
            PLOT::SignalInfo* sig = _model->signalStore().find(id);
            QCPRange vr;
            bool hasRange = false;
            if (sig) {
                QCPRange kr;
                hasRange = sig->buffer.range(kr, vr);
            }
            if (!hasRange && !graph->data()->isEmpty()) {
                bool found = false;
                vr = graph->data()->valueRange(found);
                hasRange = found;
            }
            if (hasRange) {
                const double span = vr.size() > 0 ? vr.size() : 1.0;
                m_refs->setHorizontal(vr.lower + span * 0.25, vr.lower + span * 0.75);
                m_labelAnchor = PLOT::Refs::Line::H1;
                _updateLabels();
            }
        }
    } else if (type == PLOT::ITEM_AXIS && axisRect) {
        m_refs->setActiveRect(axisRect);
    }
    replot(QCustomPlot::rpQueuedReplot);
    emit pressedPlot(type, item);
}

void PlotCustom::selectSignal(uint64_t id)
{
    if (!_model) return;
    TreeNode* node = _model->getNode(id);
    if (!node || !node->plotData) return;
    const auto container = node->plotData->getData();
    for (int i = 0; i < graphCount(); ++i) {
        if (graph(i) && graph(i)->data() == container) {
            setCurrentPlot(PLOT::ITEM_GRAPH, graph(i));
            return;
        }
    }
}

void PlotCustom::setTicks()
{
}

void PlotCustom::_resizeEvent()
{
    //qInfo()<<"resizeEvent"<<event->size();
    int interval = plotType == PLOT::TYPE_moreXmoreY ? 80 : 80;
    auto rects = this->axisRects();
    for (QCPAxisRect* rect : rects)
    {
        // qDebug() << "AxisRect rect:" << rect->rect().size();
        auto width = rect->width();
        auto height = rect->height();
        auto x_axis = rect->axes(QCPAxis::atBottom);
        auto y_axis = rect->axes(QCPAxis::atLeft);
        for (auto axis : x_axis)
        {
            axis->ticker()->setTickCount(width / interval ? width / interval : 3); // 启用自动刻度
        }
        for (auto axis : y_axis)
        {
            axis->ticker()->setTickCount(height / interval ? height / interval : 3); // 启用自动刻度
        }
    }
}

void PlotCustom::_updateRangeWithPadding()
{
    constexpr double kPadRatio = 0.10;
    const auto rects = this->axisRects();
    for (QCPAxisRect* rect : rects) {
        QCPAxis* xAxis = rect->axis(QCPAxis::atBottom);
        QCPAxis* yAxis = rect->axis(QCPAxis::atLeft);
        const auto graphs = rect->graphs();
        if (!xAxis || !yAxis || graphs.isEmpty()) continue;

        // 优先使用信号缓冲的 O(1) 缓存边界，避免全量遍历
        double xMin = 0.0, xMax = 0.0, yMin = 0.0, yMax = 0.0;
        bool hasData = false;
        auto mergeRange = [&](const QCPRange& kr, const QCPRange& vr) {
            if (!hasData) {
                xMin = kr.lower; xMax = kr.upper;
                yMin = vr.lower; yMax = vr.upper;
                hasData = true;
            } else {
                xMin = qMin(xMin, kr.lower); xMax = qMax(xMax, kr.upper);
                yMin = qMin(yMin, vr.lower); yMax = qMax(yMax, vr.upper);
            }
        };
        for (QCPGraph* graph : graphs) {
            TreeNode* node = _model ? _model->getPlot(graph->data()) : nullptr;
            PLOT::SignalInfo* sig = node && node->plotData
                ? _model->signalStore().find(node->plotData->getId()) : nullptr;
            QCPRange kr, vr;
            if (sig && sig->buffer.range(kr, vr)) {
                mergeRange(kr, vr);
            } else if (!graph->data()->isEmpty()) {
                // 兼容外部直接写入容器的信号（如直方图演示）
                bool fk = false, fv = false;
                kr = graph->data()->keyRange(fk);
                vr = graph->data()->valueRange(fv);
                if (fk && fv) mergeRange(kr, vr);
            }
        }
        if (!hasData) continue;

        // 与原“采样区间”一致的窗口，再向两侧各留 10% 空白，避免贴边
        double left = xMin, right = xMax;
        if (qFuzzyCompare(left, right) || (right - left) < xInterval) {
            right = left + xInterval;
        } else {
            left = right - xInterval;
        }
        const double padX = (right - left) * kPadRatio;
        xAxis->setRange(left - padX, right + padX);

        // Y 轴只扫描可见 X 区间内的数据点，并留 10% 空白
        const QCPRange visibleKey(left - padX, right + padX);
        double visYMin = 0.0, visYMax = 0.0;
        bool hasVisible = false;
        for (QCPGraph* graph : graphs) {
            bool found = false;
            const QCPRange vr = graph->data()->valueRange(found, QCP::sdBoth, visibleKey);
            if (found) {
                if (!hasVisible) {
                    visYMin = vr.lower; visYMax = vr.upper;
                    hasVisible = true;
                } else {
                    visYMin = qMin(visYMin, vr.lower);
                    visYMax = qMax(visYMax, vr.upper);
                }
            }
        }
        if (!hasVisible) {
            visYMin = yMin; visYMax = yMax;
        }
        double spanY = visYMax - visYMin;
        if (!std::isfinite(spanY) || spanY <= 0.0) {
            spanY = 1.0;
        }
        const double padY = spanY * kPadRatio;
        yAxis->setRange(visYMin - padY, visYMax + padY);
    }
}

void PlotCustom::_applyLabel(QCPItemTracer* tracer, QCPItemText* label,
                             double key, double value, bool visible)
{
    if (!tracer || !label) return;
    tracer->setVisible(visible);
    label->setVisible(visible);
    if (!visible) return;
    tracer->setGraphKey(key);
    tracer->updatePosition();
    label->setText(QString("%1, %2").arg(key, 0, 'f', 1).arg(value, 0, 'g', 6));
}

bool PlotCustom::_findNearestByKey(QCPGraph* graph, double key,
                                   double* outKey, double* outValue)
{
    if (!graph || !outKey || !outValue) return false;
    const auto data = graph->data();
    if (data->isEmpty()) return false;
    auto begin = data->constBegin();
    auto end = data->constEnd();
    auto it = std::lower_bound(begin, end, key,
        [](const QCPGraphData& d, double k) { return d.key < k; });
    auto chosen = it;
    if (it == begin) {
        chosen = begin;
    } else if (it == end) {
        chosen = end - 1;
    } else {
        auto prev = it - 1;
        chosen = (key - prev->key <= it->key - key) ? prev : it;
    }
    *outKey = chosen->key;
    *outValue = chosen->value;
    return true;
}

bool PlotCustom::_findNearestByValue(QCPGraph* graph, double value,
                                     double* outKey, double* outValue)
{
    if (!graph || !outKey || !outValue) return false;
    const auto data = graph->data();
    if (data->isEmpty()) return false;
    auto chosen = data->constBegin();
    double bestDist = qAbs(chosen->value - value);
    for (auto it = chosen + 1; it != data->constEnd(); ++it) {
        const double d = qAbs(it->value - value);
        if (d < bestDist) {
            bestDist = d;
            chosen = it;
        }
    }
    *outKey = chosen->key;
    *outValue = chosen->value;
    return true;
}

void PlotCustom::_initRefsFromData(bool force)
{
    if (!force && m_refs->isInitialized()) return;
    double xMin = 0.0, xMax = 0.0, yMin = 0.0, yMax = 0.0;
    bool has = false;
    auto merge = [&](const QCPRange& kr, const QCPRange& vr) {
        if (!has) {
            xMin = kr.lower; xMax = kr.upper;
            yMin = vr.lower; yMax = vr.upper;
            has = true;
        } else {
            xMin = qMin(xMin, kr.lower); xMax = qMax(xMax, kr.upper);
            yMin = qMin(yMin, vr.lower); yMax = qMax(yMax, vr.upper);
        }
    };
    for (int i = 0; i < graphCount(); ++i) {
        QCPGraph* g = graph(i);
        if (!g || g->data()->isEmpty()) continue;
        TreeNode* node = _model ? _model->getPlot(g->data()) : nullptr;
        PLOT::SignalInfo* sig = node && node->plotData
            ? _model->signalStore().find(node->plotData->getId()) : nullptr;
        QCPRange kr, vr;
        if (sig && sig->buffer.range(kr, vr)) {
            merge(kr, vr);
        } else {
            bool fk = false, fv = false;
            kr = g->data()->keyRange(fk);
            vr = g->data()->valueRange(fv);
            if (fk && fv) merge(kr, vr);
        }
    }
    if (has) {
        m_refs->resetToRange(QCPRange(xMin, xMax), QCPRange(yMin, yMax));
    }
}

void PlotCustom::_updateLabelsForDrag(PLOT::Refs::Line line, double coord)
{
    Q_UNUSED(coord);
    m_labelAnchor = line;
    _updateLabels();
}

void PlotCustom::_updateLabels()
{
    const bool showLabels = m_refs->labelsVisible();
    PLOT::Refs::Line anchor = m_labelAnchor;
    if (anchor == PLOT::Refs::Line::None) {
        if (m_refs->verticalVisible()) anchor = PLOT::Refs::Line::V1;
        else if (m_refs->horizontalVisible()) anchor = PLOT::Refs::Line::H1;
    }
    const bool snapV = PLOT::Refs::isVertical(anchor);
    double anchorCoord = 0.0;
    switch (anchor) {
        case PLOT::Refs::Line::V1: anchorCoord = m_refs->v1(); break;
        case PLOT::Refs::Line::V2: anchorCoord = m_refs->v2(); break;
        case PLOT::Refs::Line::H1: anchorCoord = m_refs->h1(); break;
        case PLOT::Refs::Line::H2: anchorCoord = m_refs->h2(); break;
        default: break;
    }
    const bool hasAnchor = anchor != PLOT::Refs::Line::None && m_refs->isInitialized();

    for (auto it = _tracerMap.constBegin(); it != _tracerMap.constEnd(); ++it) {
        QCPItemTracer* tracer = it.key();
        QCPItemText* label = it.value();
        QCPGraph* graph = tracer ? tracer->graph() : nullptr;
        if (!showLabels || !graph || graph->data()->isEmpty() || !graph->visible()) {
            _applyLabel(tracer, label, 0, 0, false);
            continue;
        }
        double k = 0.0, v = 0.0;
        bool found = false;
        if (hasAnchor) {
            found = snapV ? _findNearestByKey(graph, anchorCoord, &k, &v)
                          : _findNearestByValue(graph, anchorCoord, &k, &v);
        }
        if (!found) {
            const auto* last = graph->data()->at(graph->data()->size() - 1);
            k = last->key;
            v = last->value;
        }
        _applyLabel(tracer, label, k, v, true);
    }
}

void PlotCustom::_showHoverLabel(QCPGraph* target, double key, double value)
{
    _hoverGraph = target;
    for (auto it = _tracerMap.constBegin(); it != _tracerMap.constEnd(); ++it) {
        QCPItemTracer* tracer = it.key();
        QCPItemText* label = it.value();
        if (tracer && tracer->graph() == target) {
            _applyLabel(tracer, label, key, value, true);
        } else {
            _applyLabel(tracer, label, 0, 0, false);
        }
    }
}

void PlotCustom::_replot() {

    _updateTimerEn = true;
    if (this->isVisible())
    {
        if (_xCheckBox) {
            _updateRangeWithPadding();
            if (m_dragLine == PLOT::Refs::Line::None && !_hoverGraph) {
                _updateLabels();
            }
        } else if (m_dragLine == PLOT::Refs::Line::None && !_hoverGraph) {
            _updateLabels();
        }
        m_refs->updateTexts();
        this->replot(QCustomPlot::rpQueuedReplot);
    }
    upRang = false;
}

void PlotCustom::resizeEvent(QResizeEvent* event)
{
    QCustomPlot::resizeEvent(event);
    _resizeEvent();
}

QCPGraph* PlotCustom::graphAt(const QPoint& pos, double tolerance) const
{
    // 直接按像素距离找最近曲线：不受 tracer/label 等顶层 item 抢占影响
    QCPGraph* best = nullptr;
    double bestDist = tolerance > 0.0 ? tolerance : selectionTolerance();
    for (int i = 0; i < graphCount(); ++i) {
        QCPGraph* graph = this->graph(i);
        if (!graph || !graph->visible() || graph->data()->isEmpty()) continue;
        QVariant details;
        const double dist = graph->selectTest(pos, false, &details);
        if (dist >= 0 && dist < bestDist) {
            bestDist = dist;
            best = graph;
        }
    }
    return best;
}

void PlotCustom::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu(this);
    QAction* autoAction = menu.addAction(QString("自适应"));
    QAction* saveAction = menu.addAction("Save");
    menu.addSeparator();

    QAction* labelsAction = menu.addAction("显示数据标签");
    labelsAction->setCheckable(true);
    labelsAction->setChecked(m_refs->labelsVisible());
    QAction* vAction = menu.addAction("显示竖直参考线");
    vAction->setCheckable(true);
    vAction->setChecked(m_refs->verticalVisible());
    QAction* hAction = menu.addAction("显示水平参考线");
    hAction->setCheckable(true);
    hAction->setChecked(m_refs->horizontalVisible());
    menu.addSeparator();
    QAction* setVAction = menu.addAction("设置竖直参考线数值...");
    QAction* setHAction = menu.addAction("设置水平参考线数值...");
    QAction* dxLimitAction = menu.addAction(QString("限制竖直间距 dx (当前 %1，0=不限制)...")
        .arg(m_refs->dxLimit(), 0, 'f', 2));
    QAction* dyLimitAction = menu.addAction(QString("限制水平间距 dy (当前 %1，0=不限制)...")
        .arg(m_refs->dyLimit(), 0, 'f', 2));
    QAction* resetRefsAction = menu.addAction("重置参考线位置");
    menu.addSeparator();

    QCPGraph* graph = graphAt(event->pos());
    TreeNode* node = (graph && _model) ? _model->getPlot(graph->data()) : nullptr;
    QAction* clearAction = nullptr;
    QAction* deleteAction = nullptr;
    if (node && node->plotData) {
        const QString name = node->plotData->getName();
        clearAction = menu.addAction(QString("清空信号 %1").arg(name));
        deleteAction = menu.addAction(QString("删除信号 %1").arg(name));
        menu.addSeparator();
    }
    QAction* exitAction = menu.addAction("Exit");

    QAction* selectedAction = menu.exec(event->globalPos());

    if (selectedAction == autoAction)
    {
        if (_xCheckBox) {
            _updateRangeWithPadding();
        } else {
            for (auto i = 0; i < this->graphCount(); i++)
            {
                this->graph(i)->rescaleAxes();
            }
            constexpr double kPadRatio = 0.10;
            for (QCPAxisRect* rect : axisRects()) {
                for (QCPAxis::AxisType t : {QCPAxis::atBottom, QCPAxis::atLeft}) {
                    if (auto* axis = rect->axis(t)) {
                        QCPRange r = axis->range();
                        const double span = r.size() > 0 ? r.size() : 1.0;
                        axis->setRange(r.lower - span * kPadRatio, r.upper + span * kPadRatio);
                    }
                }
            }
        }
        m_refs->updateTexts();
        replot(QCustomPlot::rpQueuedReplot);
    }
    else if (selectedAction == saveAction)
    {
        const QString path = QFileDialog::getSaveFileName(this, "保存曲线", QString(), "PNG (*.png)");
        if (!path.isEmpty()) {
            savePng(path);
        }
    }
    else if (selectedAction == labelsAction)
    {
        setRefsVisible(labelsAction->isChecked(), m_refs->verticalVisible(), m_refs->horizontalVisible());
    }
    else if (selectedAction == vAction)
    {
        setRefsVisible(m_refs->labelsVisible(), vAction->isChecked(), m_refs->horizontalVisible());
    }
    else if (selectedAction == hAction)
    {
        setRefsVisible(m_refs->labelsVisible(), m_refs->verticalVisible(), hAction->isChecked());
    }
    else if (selectedAction == setVAction)
    {
        bool ok1 = false, ok2 = false;
        const double x1 = QInputDialog::getDouble(this, "竖直参考线 V1", "X 坐标：",
            m_refs->v1(), -1e12, 1e12, 2, &ok1);
        if (ok1) {
            const double x2 = QInputDialog::getDouble(this, "竖直参考线 V2", "X 坐标：",
                m_refs->v2(), -1e12, 1e12, 2, &ok2);
            if (ok2) {
                setVerticalRefs(x1, x2);
                replot(QCustomPlot::rpQueuedReplot);
            }
        }
    }
    else if (selectedAction == setHAction)
    {
        bool ok1 = false, ok2 = false;
        const double y1 = QInputDialog::getDouble(this, "水平参考线 H1", "Y 坐标：",
            m_refs->h1(), -1e12, 1e12, 2, &ok1);
        if (ok1) {
            const double y2 = QInputDialog::getDouble(this, "水平参考线 H2", "Y 坐标：",
                m_refs->h2(), -1e12, 1e12, 2, &ok2);
            if (ok2) {
                setHorizontalRefs(y1, y2);
                replot(QCustomPlot::rpQueuedReplot);
            }
        }
    }
    else if (selectedAction == dxLimitAction)
    {
        bool ok = false;
        const double limit = QInputDialog::getDouble(this, "限制竖直间距 dx",
            "两根竖直参考线固定间距（0 表示不限制）：",
            m_refs->dxLimit(), 0.0, 1e12, 2, &ok);
        if (ok) {
            setDxLimit(limit);
            _updateLabels();
            replot(QCustomPlot::rpQueuedReplot);
        }
    }
    else if (selectedAction == dyLimitAction)
    {
        bool ok = false;
        const double limit = QInputDialog::getDouble(this, "限制水平间距 dy",
            "两根水平参考线固定间距（0 表示不限制）：",
            m_refs->dyLimit(), 0.0, 1e12, 2, &ok);
        if (ok) {
            setDyLimit(limit);
            _updateLabels();
            replot(QCustomPlot::rpQueuedReplot);
        }
    }
    else if (selectedAction == resetRefsAction)
    {
        resetRefs();
        replot(QCustomPlot::rpQueuedReplot);
    }
    else if (selectedAction == clearAction && graph)
    {
        emit clearSignalRequested(graph);
    }
    else if (selectedAction == deleteAction && graph)
    {
        emit deleteSignalRequested(graph);
    }
    else if (selectedAction == exitAction)
    {
        QApplication::quit();
    }
}

void PlotCustom::mousePressEvent(QMouseEvent* event)
{
    QCustomPlot::mousePressEvent(event);

    // 优先命中 4 根可拖动参考线（V1/V2/H1/H2），按所属轴矩形映射坐标
    QCPAxisRect* hitRect = nullptr;
    const auto refLine = m_refs->hitTest(event->pos(), &hitRect);
    if (refLine != PLOT::Refs::Line::None) {
        m_dragLine = refLine;
        m_dragRect = hitRect;
        setCursor(PLOT::Refs::isVertical(refLine) ? Qt::SizeHorCursor : Qt::SizeVerCursor);
        return;
    }

    QVariant info;
    auto obj = layerableAt(event->pos(), true, &info);
    if (obj && info.canConvert<QCPAxis::SelectablePart>()) {
        setCursor(Qt::ClosedHandCursor);
        setCurrentPlot(PLOT::ITEM_AXIS, obj);
        return;
    }
    // 当前信号判定：按到曲线的像素距离选择，避免 tracer/label 等顶层 item 抢占点击
    QCPGraph* graph = graphAt(event->pos(), 20.0);
    if (graph) {
        setCursor(Qt::SizeAllCursor);
        setCurrentPlot(PLOT::ITEM_GRAPH, graph);
        return;
    }
    if (obj && qobject_cast<QCPItemStraightLine*>(obj)) {
        setCursor(Qt::SizeHorCursor);
    }
}


void PlotCustom::mouseReleaseEvent(QMouseEvent* event)
{
    m_dragLine = PLOT::Refs::Line::None;
    m_dragRect = nullptr;
    setCursor(Qt::ArrowCursor);
    QCustomPlot::mouseReleaseEvent(event);
}

void PlotCustom::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragLine != PLOT::Refs::Line::None)
    {
        // 拖动竖直参考线：所有标签随参考线移动到对应 x 位置；
        // 拖动水平参考线：标签吸附到该 y 值附近的数据点
        const bool vertical = PLOT::Refs::isVertical(m_dragLine);
        QCPAxis* axis = m_dragRect
            ? m_dragRect->axis(vertical ? QCPAxis::atBottom : QCPAxis::atLeft) : nullptr;
        if (!axis) {
            for (QCPAxisRect* rect : axisRects()) {
                axis = rect->axis(vertical ? QCPAxis::atBottom : QCPAxis::atLeft);
                if (axis) break;
            }
        }
        if (!axis) return;
        const double coord = vertical
            ? axis->pixelToCoord(event->pos().x())
            : axis->pixelToCoord(event->pos().y());
        m_refs->setDragged(m_dragLine, coord, m_dragRect);
        _updateLabelsForDrag(m_dragLine, coord);
        replot(QCustomPlot::rpQueuedReplot);
        return;
    }

    if (!_xCheckBox)
    {
        // 非“采样区间”模式：数字标签可移动到任意数据点查看对应数据
        QCPGraph* graph = graphAt(event->pos());
        if (graph && !graph->data()->isEmpty() && graph->keyAxis()) {
            const double x = graph->keyAxis()->pixelToCoord(event->pos().x());
            double k = 0.0, v = 0.0;
            if (_findNearestByKey(graph, x, &k, &v)) {
                _showHoverLabel(graph, k, v);
                setCursor(Qt::CrossCursor);
                replot(QCustomPlot::rpQueuedReplot);
                return;
            }
        }
        _hoverGraph = nullptr;
        _updateLabels();
        setCursor(Qt::ArrowCursor);
        replot(QCustomPlot::rpQueuedReplot);
        return;
    }

    QCustomPlot::mouseMoveEvent(event);
}

void PlotCustom::leaveEvent(QEvent* event)
{
    if (m_dragLine == PLOT::Refs::Line::None && !_xCheckBox) {
        _hoverGraph = nullptr;
        _updateLabels();
        setCursor(Qt::ArrowCursor);
        replot(QCustomPlot::rpQueuedReplot);
    }
    QCustomPlot::leaveEvent(event);
}


void PlotCustom::_initUI()
{
    setBackground(QColor(234, 234, 234));

   //setOpenGl(true, 4);
  //  setOpenGl(false);
    setNotAntialiasedElements(QCP::aeAll);
    setNoAntialiasingOnDrag(true);

    qInfo()<<"opengl:"<<this->openGl();
    m_dragLine = PLOT::Refs::Line::None;
    m_dragRect = nullptr;
    _hoverGraph = nullptr;
    _tracerMap.clear();
    // QCPMarginGroup 是 QObject 子对象，plotLayout()->clear() 不会删除它们，
    // 每次重建 UI 前必须显式清理，否则随刷新次数不断累积
    qDeleteAll(findChildren<QCPMarginGroup*>());
    plotLayout()->clear();
    this->clearGraphs();
    this->clearItems();
    this->clearPlottables();

    //   setMaximumSize(QSize(0, 0));
    this->setInteractions(
        QCP::iSelectPlottables |
        QCP::iSelectAxes |
        QCP::iSelectLegend |
        QCP::iSelectItems |
        QCP::iMultiSelect |
        QCP::iRangeDrag |
        QCP::iRangeZoom
    );
    this->plotLayout()->setColumnSpacing(0);
    this->plotLayout()->setRowSpacing(0);
    this->plotLayout()->setWrap(1);
}
void PlotCustom::_initQCPGraph(QCPAxisRect* axisRect,QCPGraph * graph,QColor color)
{
    auto _tracer = new QCPItemTracer(this);
    _tracer->setClipAxisRect(axisRect);
    _tracer->setStyle(QCPItemTracer::tsCircle);
    _tracer->setSize(3);
    _tracer->setPen(QPen(Qt::black));
    _tracer->setBrush(QBrush(Qt::NoBrush));
    _tracer->position->setTypeX(QCPItemPosition::ptPlotCoords);
    _tracer->position->setTypeY(QCPItemPosition::ptPlotCoords);
    // 绑定曲线，只在曲线的数据点上出现
    _tracer->setGraph(graph);
    _tracer->setInterpolating(false);   // 标签吸附到真实数据点
   // _tracer->setVisible(false);//默认隐藏

    auto _label = new QCPItemText(this);
    _label->setClipAxisRect(axisRect);
    _label->setPadding(QMargins(3, 3, 3, 3));
    _label->setPen(QPen(Qt::black));
    _label->setBrush(QBrush(color));
    if (color.lightness() > 80) {
        _label->setColor(Qt::black);
    }
    else {
        _label->setColor(Qt::white);
    }
    _label->setText("");
    _label->setTextAlignment(Qt::AlignLeft);
    _label->setPositionAlignment(Qt::AlignRight);
    _label->position->setParentAnchor(_tracer->position);

    // 初始化显示坐标
    _label->setText(QString("%1,%2").arg(_tracer->position->key()).arg(_tracer->position->value()));


    _tracerMap.insert(_tracer,_label);


    //connect(infLine,&QCPItemStraightLine::)

    graph->setAdaptiveSampling(true);
    // 设置曲线样式
    graph->setPen(QPen(color)); // 线颜色
    graph->setLineStyle(QCPGraph::lsLine); // 折线
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssPlusSquare, color,2));

}
void PlotCustom::_initAxis(QCPAxisRect* axisRect, QCPAxis* _xAxis, QCPAxis* _yAxis)
{
    _yAxis->setOffset(0);
    _yAxis->setLabelPadding(0);
    _yAxis->setTickLabelPadding(10);
    // QFont font;
    // font.setPointSize(10);
    // _yAxis->setLabelFont(font);
    // _yAxis->setTickLabelFont(font);

    // 配置网格线
    _yAxis->grid()->setVisible(true);
    _yAxis->grid()->setSubGridVisible(false);
    //_yAxis->setTickLabelSide(QCPAxis::lsInside);

    axisRect->setAutoMargins(QCP::MarginSide::msLeft | QCP::MarginSide::msRight);
    axisRect->setRangeDrag(Qt::Horizontal | Qt::Vertical); //水平方向拖动
    axisRect->setRangeZoom(Qt::Horizontal | Qt::Vertical); //水平方向缩放
    axisRect->setMargins(QMargins(0, 0, 0, 20));
    axisRect->setRangeZoomFactor(0.85); // 设置缩放因子，小于1表示缩小，大于1表示放大
    axisRect->setRangeZoomAxes(_xAxis, _yAxis); //设置缩放的绑定轴
    axisRect->setRangeDragAxes(_xAxis, _yAxis); //设置拖拽的绑定轴
    // 配置轴的边距
    axisRect->setAutoMargins(QCP::msAll);

    axisRect->axis(QCPAxis::atLeft)->grid()->setZeroLinePen(Qt::NoPen);

    //connect(_xAxis,QOverload<const QCPRange &>(&QCPAxis::rangeChanged),this,&PlotCustom::setTicks);
}

QCPGraph* PlotCustom::_oneXoneY()
{
    QCPGraph* graph = nullptr;
    _initUI();
    if (_model == nullptr)
    {
        return graph;
    }
    auto root = _model->root();
    auto marginGroup = new QCPMarginGroup(this);
    auto axisRect = new QCPAxisRect(this, false);
    this->plotLayout()->addElement(0, 0, axisRect);
    axisRect->setMarginGroup(QCP::msLeft, marginGroup);
    auto _xAxis = axisRect->addAxis(QCPAxis::atBottom);

    QCPAxis* _yAxis = axisRect->addAxis(QCPAxis::atLeft);
    _initAxis(axisRect, _xAxis, _yAxis);

    for (auto const& group : *root)
    {
        for (auto const& plot : *group)
        {
            if (!plot->plotData || !plot->plotData->isVisible()) { continue; }


            _yAxis->setLabel((plot->plotData->getName()));
            // 创建曲线
            graph = this->addGraph(_xAxis, _yAxis);
            graph->setData(plot->plotData->getData());
            _initQCPGraph(axisRect,graph,plot->plotData->getColor());

            _yAxis->setLabelColor(plot->plotData->getColor());
            _yAxis->setTickLabelColor(plot->plotData->getColor());

            //  graph->rescaleAxes();
        }
    }
    QTimer::singleShot(1, this, [this]()
    {
        if (_xCheckBox) {
            _updateRangeWithPadding();
            _updateLabels();
            m_refs->updateTexts();
        } else {
            for (auto i = 0; i < this->graphCount(); i++)
            {
                this->graph(i)->rescaleAxes();
            }
        }
    });
    return graph;
}

QCPGraph* PlotCustom::_oneXmoreY()
{
    QCPGraph* graph = nullptr;
    _initUI();
    if (_model == nullptr)
    {
        return graph;
    }
    auto root = _model->root();
    auto marginGroup = new QCPMarginGroup(this);
    auto axisRect = new QCPAxisRect(this, false);
    this->plotLayout()->addElement(0, 0, axisRect);
    auto _xAxis = axisRect->addAxis(QCPAxis::atBottom);

    for (auto const& group : *root)
    {
        for (auto const& plot : *group)
        {
            if (!plot->plotData || !plot->plotData->isVisible()) { continue; }
            auto _yAxis = axisRect->addAxis(QCPAxis::atLeft);
            _yAxis->setLabel((plot->plotData->getName()));
            axisRect->setMarginGroup(QCP::msLeft, marginGroup);
            _initAxis(axisRect, _xAxis, _yAxis);
            // 创建曲线
            graph = this->addGraph(_xAxis, _yAxis);
            _initQCPGraph(axisRect,graph,plot->plotData->getColor());

            graph->setData(plot->plotData->getData());

            _yAxis->setLabelColor(plot->plotData->getColor());
            _yAxis->setTickLabelColor(plot->plotData->getColor());
            //  graph->rescaleAxes();
        }
    }
    QTimer::singleShot(1, this, [this]()
    {
        if (_xCheckBox) {
            _updateRangeWithPadding();
            _updateLabels();
            m_refs->updateTexts();
        } else {
            for (auto i = 0; i < this->graphCount(); i++)
            {
                this->graph(i)->rescaleAxes();
            }
        }
    });
    return graph;
}

QCPGraph* PlotCustom::_moreXmoreY()
{
    QCPGraph* graph = nullptr;
    _initUI();
    if (_model == nullptr)
    {
        return graph;
    }
    auto root = _model->root();
    auto marginGroup = new QCPMarginGroup(this);

    int i = 0;
    for (auto const& group : *root)
    {
        for (auto const& plot : *group)
        {
            if (!plot->plotData || !plot->plotData->isVisible()) { continue; }
            auto axisRect = new QCPAxisRect(this, false);
            this->plotLayout()->addElement(i, 0, axisRect);
            auto _xAxis = axisRect->addAxis(QCPAxis::atBottom);
            auto _yAxis = axisRect->addAxis(QCPAxis::atLeft);
            _yAxis->setLabel((plot->plotData->getName()));
            axisRect->setMarginGroup(QCP::msLeft, marginGroup);
            _initAxis(axisRect, _xAxis, _yAxis);
            // 创建曲线
            graph = this->addGraph(_xAxis, _yAxis);
            _initQCPGraph(axisRect,graph,plot->plotData->getColor());


            graph->setData(plot->plotData->getData());

            _yAxis->setLabelColor(plot->plotData->getColor());
            _yAxis->setTickLabelColor(plot->plotData->getColor());

            i++;
        }
    }
    for (auto i = 0; i < this->graphCount(); i++)
    {
        for (auto j = 0; j < this->graphCount(); j++)
        {
            if (i == j) { continue; }
            connect(this->graph(i)->keyAxis(), QOverload<const QCPRange&>::of(&QCPAxis::rangeChanged),
                    this->graph(j)->keyAxis(), QOverload<const QCPRange&>::of(&QCPAxis::setRange));
        }
    }
    QTimer::singleShot(1, this, [this]()
    {
        if (_xCheckBox) {
            _updateRangeWithPadding();
            _updateLabels();
            m_refs->updateTexts();
        } else {
            for (auto i = 0; i < this->graphCount(); i++)
            {
                this->graph(i)->rescaleAxes();
            }
        }
    });
    return graph;
}

void PlotCustom::_resetUI()
{

    QCPGraph* graph = nullptr;

    switch (plotType)
    {
    case PLOT::TYPE_oneXoneY:
        graph =_oneXoneY();
        break;
    case PLOT::TYPE_oneXmoreY:
        graph =_oneXmoreY();
        break;
    case PLOT::TYPE_moreXmoreY:
        graph =_moreXmoreY();
        break;
    default:
        break;
    }


    // 为每个轴矩形重建参考线（关键：解决多图表/多轴矩形下参考线只映射到一个区域的问题）
    m_refs->rebuild(axisRects());
    // 重建后若当前信号仍在，恢复水平参考线对其纵轴的吸附
    bool currentValid = false;
    for (int i = 0; i < graphCount(); ++i) {
        if (m_currentGraph && this->graph(i) == m_currentGraph.data()) {
            currentValid = true;
            break;
        }
    }
    if (currentValid && m_currentGraph->valueAxis()) {
        QCPAxis* yAxis = m_currentGraph->valueAxis();
        m_refs->setActiveRect(yAxis->axisRect());
        m_refs->setHorizontalAxis(yAxis->axisRect(), yAxis);
    } else {
        m_currentGraph = nullptr;
    }
    _initRefsFromData();

    // 初次重建时立即按 10% 留白适配范围并刷新标签
    if (_xCheckBox) {
        _updateRangeWithPadding();
    }
    _updateLabels();
    m_refs->updateTexts();
    return;
    QTimer::singleShot(100, this, [this]()
    {
        _resizeEvent();
    });
}
