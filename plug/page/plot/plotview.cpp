//
// Created by 25137 on 25-9-27.
//

 #include "plotview.h"
#include <QAction>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QMenu>
#include <QSignalBlocker>
#include <QSet>
#include <QSettings>
#include <QSplitter>
#include <QThread>
#include <QVBoxLayout>
#include <QComboBox>
#include <QToolBar>


#include "plottree.h"
#include "plotcustom.h"

namespace {
constexpr qint64 TREE_REFRESH_INTERVAL_MS = 50;
}

PlotView::PlotView(QWidget* parent) :
    PageBase(parent), _graphView(new PlotCustom(ui())),
    _treeView(new PlotTree(ui())), _toolBar(new QToolBar(ui())), _modleComboBox(new QComboBox(ui())),
    _xSpinBox(new QSpinBox(ui())), _xCheckBox(new QCheckBox(ui())), _model(new PlotModel(ui()))
{
    ui()->setParent(parent);
    ui()->setObjectName("Plot");

    m_inputPorts << PLUG::InputType::IN_APP_SIGNAL;

    QSettings settings(PLOT::PLOT_COMPANY, PLOT::PLOT_PRODUCT);
    const int savedType = settings.value("Plot/plotType", PLOT::TYPE_oneXoneY).toInt();
    plotType = (savedType >= PLOT::TYPE_oneXoneY && savedType <= PLOT::TYPE_moreXmoreY)
        ? savedType : PLOT::TYPE_oneXoneY;
    initUI();
    initConnect();
    m_treeRefreshTimer.start();
    QTimer::singleShot(10,this,[this]()
    {
        QSettings settings(PLOT::PLOT_COMPANY, PLOT::PLOT_PRODUCT);
       this->_xSpinBox->setValue(settings.value("Plot/_xSpinBox",100).toInt());
    });
}
PlotView* PlotView::m_plotView = nullptr;
/*PlotView* PlotView::instance(QWidget* parent)
{
    if (m_plotView == nullptr)
    {
        m_plotView = new PlotView(parent);
    }
    return m_plotView;
}*/
PlotView::~PlotView()
{
   // qInfo()<<"~PlotView";
}
void PlotView::expandAll() const {
	_treeView->expandAll();
}
void PlotView::clear()
{
    if (_model) {
        _model->clear();
    }
    if (_graphView) {
        _graphView->replot(QCustomPlot::rpQueuedReplot);
    }
}

void PlotView::setMaxPoints(int maxPoints)
{
    _model->signalStore().setDefaultMaxPoints(maxPoints);
}

int PlotView::maxPoints() const
{
    return _model->signalStore().defaultMaxPoints();
}

void PlotView::setRefsVisible(bool labels, bool vertical, bool horizontal)
{
    _graphView->setRefsVisible(labels, vertical, horizontal);
}

void PlotView::setVerticalRefs(double x1, double x2)
{
    _graphView->setVerticalRefs(x1, x2);
}

void PlotView::setHorizontalRefs(double y1, double y2)
{
    _graphView->setHorizontalRefs(y1, y2);
}

double PlotView::verticalRefDelta() const
{
    return _graphView->verticalRefDelta();
}

double PlotView::horizontalRefDelta() const
{
    return _graphView->horizontalRefDelta();
}

void PlotView::setDxLimit(double limit)
{
    _graphView->setDxLimit(limit);
}

void PlotView::setDyLimit(double limit)
{
    _graphView->setDyLimit(limit);
}

double PlotView::dxLimit() const
{
    return _graphView->dxLimit();
}

double PlotView::dyLimit() const
{
    return _graphView->dyLimit();
}

// TODO:严重性能问题，但是这个实现动态信号显示，静态可以优化


void PlotView::showPlot(uint32_t id,bool flag)
{
    _model->setCheckedById(id,flag);
}
void PlotView::initUI()
{
	m_splitter = new QSplitter(ui());
	auto layout = new QVBoxLayout(ui());

	_treeView->setModel(_model);

	_modleComboBox->addItems(QStringList()<<"单y轴" << "多y轴" << "多图表");

	_xCheckBox->setText("采样区间");
	_xCheckBox->setChecked(false);

	_xSpinBox->setRange(1,99999999);
	_xSpinBox->setValue(100);

	_toolBar->addWidget(_modleComboBox);
	_toolBar->addWidget(_xCheckBox);
	_toolBar->addWidget(_xSpinBox);

	m_splitter->addWidget(_treeView);
	m_splitter->addWidget(_graphView);
	m_splitter->setSizes(QList<int>() << 200 << 1800);

	layout->addWidget(_toolBar);
	layout->addWidget(m_splitter);

	layout->setSpacing(0);
	layout->setContentsMargins(0, 0, 0, 0);
	_toolBar->setStyleSheet("QToolBar {\
		background - color: #fbfbfb;\
		border : 1px solid #fefefe;\
		}\
		QToolBar::separator{\
			width: 2px;\
			background - color:  #fbfbfb;\
		}");

	_treeView->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	_modleComboBox->setCurrentIndex(plotType);
	_graphView->setXInterval(_xSpinBox->value());
	_graphView->setXCheckBox(_xCheckBox->isChecked());
}

void PlotView::initConnect()
{
    connect(_modleComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PlotView::setPlotType);

    connect(_xSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), this,[this](int value)
    {
        QSettings settings(PLOT::PLOT_COMPANY, PLOT::PLOT_PRODUCT);
        settings.setValue("Plot/_xSpinBox",value);
       _graphView->setXInterval(value);
    });
    connect(_xCheckBox, QOverload<int>::of(&QCheckBox::stateChanged), _graphView, &PlotCustom::setXCheckBox);

    connect(this, &PlotView::plotTypeChanged, _graphView, &PlotCustom::setPlotType);
    // 只在勾选状态变化时重建绘图 UI；数据列刷新不应触发全量重建
    connect(_model, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex&, const QModelIndex&, const QVector<int>& roles) {
                if (roles.isEmpty() || roles.contains(Qt::CheckStateRole)) {
                    _graphView->resetUI();
                }
            });
    connect(_model, &PlotModel::structureChanged, this, [this]() {
        _treeView->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
        _graphView->resetUI(_model);
    });

    connect(_treeView, &PlotTree::customContextMenuRequested,
            this, &PlotView::showTreeContextMenu);
    connect(_graphView, &PlotCustom::clearSignalRequested,
            this, &PlotView::handleClearSignalRequest);
    connect(_graphView, &PlotCustom::deleteSignalRequested,
            this, &PlotView::handleDeleteSignalRequest);
    connect(_graphView, &PlotCustom::currentSignalChanged, this, [this](uint64_t id) {
        if (TreeNode* node = _model->getNode(id)) {
            const QModelIndex idx = _model->nodeToIndex(node, 0);
            if (idx.isValid()) {
                QItemSelectionModel* sel = _treeView->selectionModel();
                const QSignalBlocker blocker(sel);
                sel->clearSelection();
                sel->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
                sel->setCurrentIndex(idx, QItemSelectionModel::Current);
            }
        }
    });
    connect(_treeView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, [this](const QModelIndex& current) {
                if (!current.isValid()) return;
                auto* node = static_cast<TreeNode*>(current.internalPointer());
                if (node && node->type == TreeNode::PlotNode && node->plotData) {
                    _graphView->selectSignal(node->plotData->getId());
                }
            });
}
TreeNode* PlotView::getPlotData(uint64_t id)
{
    return  _model->getNode(id);
}

void PlotView::addSignalData(const PLUG::_SIGNALS& _signal)
{
    // 模型/视图只能在所属线程（UI 线程）访问
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, s = _signal]() { addSignalData(s); }, Qt::QueuedConnection);
        return;
    }
    const uint64_t id = _signal.id;
    PLOT::SignalStore& store = _model->signalStore();
    const int colorIdx = store.count() % 16;
    store.appendSample(id, QString::fromStdString(_signal.name), _signal.time, _signal.value,
                       QColor(PLOT::color[colorIdx]),
                       QColor(PLOT::color[(colorIdx + 1) % 16]));

    TreeNode* node = _model->getNode(id);
    TreeNode* fre_node = _model->getNode(PLOT::SignalKey::freqId(id));
    if (!node || !node->plotData || !fre_node || !fre_node->plotData) {
        qCritical() << "addSignalData failed:" << QString::fromStdString(_signal.name);
        return;
    }

    // 限频通知视图刷新“数据/频率”两列，避免每个采样点都触发一次视图重绘
    if (m_treeRefreshTimer.elapsed() >= TREE_REFRESH_INTERVAL_MS) {
        m_treeRefreshTimer.restart();
        const QModelIndex idx = _model->nodeToIndex(node, 1);
        const QModelIndex freIdx = _model->nodeToIndex(fre_node, 1);
        if (idx.isValid()) {
            emit _model->dataChanged(idx, idx.sibling(idx.row(), 3), {Qt::DisplayRole});
        }
        if (freIdx.isValid()) {
            emit _model->dataChanged(freIdx, freIdx.sibling(freIdx.row(), 3), {Qt::DisplayRole});
        }
    }
}
void PlotView::onlyPlot(bool show)
{
    _treeView->setVisible(!show);
    m_splitter->setStretchFactor(1, 1);
}

void PlotView::_addSignalData(const QList<PLUG::_SIGNALS>& _signals)
{
    //qInfo() << QThread::currentThread();
    //    qInfo()<<_signals.size();
    for (const auto& s : _signals)
    {
        addSignalData(s);
    }
}

void PlotView::slots_IN_APP_SIGNAL(const QList<PLUG::_SIGNALS>& list)
{
	_addSignalData(list);
}

const char* PlotView::getSignal(int index) const
{
    Q_UNUSED(index);
    return nullptr;
}
const char* PlotView::getSlot(int index) const
{
   switch (index)
   {
   case 0:
       return SLOT(slots_IN_APP_SIGNAL(const QList<PLUG::_SIGNALS>&));
   case 1:
       return SLOT(_addSignalData(const QList<PLUG::_SIGNALS>&));
   default:return nullptr;
   }
}

TreeNode* PlotView::add_plotData( uint64_t id
    , QSharedPointer<QCPGraphDataContainer> &data
    , const QString plot_name
    ,int group
    ,QString color
    ) {

	auto node =_model->add_plotData(id,data,plot_name,group,color);
	_treeView->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	return node;
}

void PlotView::setCurrentPlot(int type, const QCPLayerable *item) {
	switch (type) {
		case PLOT::ITEM_AXIS:
			break;
		case PLOT::ITEM_GRAPH:
			break;
		default:qWarning("PlotView::setCurrentPlot: unknown type");
			break;
	}
}

void PlotView::enupRang() {
	_graphView->enupRang();
}

void PlotView::setPlotType(int type) {
	if (type != plotType && type >= PLOT::TYPE_oneXoneY && type <= PLOT::TYPE_moreXmoreY) {
		plotType = type;
		QSettings settings(PLOT::PLOT_COMPANY, PLOT::PLOT_PRODUCT);
		settings.setValue("Plot/plotType", plotType);
		emit plotTypeChanged(plotType);
	}
}

void PlotView::clearSignalNodes(const QList<TreeNode*>& nodes)
{
    QSet<uint64_t> cleared;
    for (TreeNode* node : nodes) {
        if (!node || node->type != TreeNode::PlotNode || !node->plotData) continue;
        const uint64_t id = node->plotData->getId();
        if (cleared.contains(id)) continue;
        cleared.insert(id);
        _model->clearPlotNode(node);
    }
    if (!cleared.isEmpty()) {
        _graphView->replot(QCustomPlot::rpQueuedReplot);
    }
}

void PlotView::deleteSignalNodes(const QList<TreeNode*>& nodes)
{
    // 仅移除当前信号，不阻止后续数据按原规则重新生成
    QSet<uint64_t> deleted;
    for (TreeNode* node : nodes) {
        if (!node || node->type != TreeNode::PlotNode || !node->plotData) continue;
        const uint64_t id = node->plotData->getId();
        if (deleted.contains(id)) continue;
        deleted.insert(id);
        _model->removePlotNode(node);
    }
}

void PlotView::handleClearSignalRequest(const QCPGraph* graph)
{
    if (!graph) return;
    if (TreeNode* node = _model->getPlot(graph->data())) {
        clearSignalNodes({node});
    }
}

void PlotView::handleDeleteSignalRequest(const QCPGraph* graph)
{
    if (!graph) return;
    if (TreeNode* node = _model->getPlot(graph->data())) {
        deleteSignalNodes({node});
    }
}

void PlotView::showTreeContextMenu(const QPoint& pos)
{
    const QModelIndex clicked = _treeView->indexAt(pos);
    TreeNode* clickedNode = clicked.isValid()
        ? static_cast<TreeNode*>(clicked.internalPointer()) : nullptr;

    QList<TreeNode*> targets;
    QSet<TreeNode*> seen;
    auto addPlotNode = [&](TreeNode* n) {
        if (n && n->type == TreeNode::PlotNode && n->plotData && !seen.contains(n)) {
            seen.insert(n);
            targets.append(n);
        }
    };

    if (clickedNode && clickedNode->type == TreeNode::PlotNode) {
        const auto selected = _treeView->selectionModel()->selectedIndexes();
        bool clickedSelected = false;
        for (const QModelIndex& idx : selected) {
            if (idx.column() == 0 && idx.internalPointer() == clickedNode) {
                clickedSelected = true;
                break;
            }
        }
        if (clickedSelected) {
            for (const QModelIndex& idx : selected) {
                if (idx.column() == 0) {
                    addPlotNode(static_cast<TreeNode*>(idx.internalPointer()));
                }
            }
        } else {
            addPlotNode(clickedNode);
        }
    } else if (clickedNode && clickedNode->type == TreeNode::GroupNode) {
        for (auto const& child : *clickedNode) {
            addPlotNode(child);
        }
    }

    QList<TreeNode*> allNodes;
    for (auto const& group : *_model->root()) {
        for (auto const& child : *group) {
            allNodes.append(child);
        }
    }

    QMenu menu(_treeView);
    const QString suffix = targets.size() > 1 ? QString(" (%1)").arg(targets.size()) : QString();
    QAction* clearSel = targets.isEmpty() ? nullptr : menu.addAction(QString("清空信号") + suffix);
    QAction* deleteSel = targets.isEmpty() ? nullptr : menu.addAction(QString("删除信号") + suffix);
    QAction* limitSel = targets.isEmpty() ? nullptr : menu.addAction(QString("设置数据上限...") + suffix);
    if (clearSel || deleteSel || limitSel) {
        menu.addSeparator();
    }
    QAction* clearAll = menu.addAction("清空全部信号");
    QAction* deleteAll = menu.addAction("删除全部信号");
    QAction* limitAll = menu.addAction("设置默认数据上限...");

    QAction* action = menu.exec(_treeView->viewport()->mapToGlobal(pos));
    if (!action) return;
    if (action == clearSel) {
        clearSignalNodes(targets);
    } else if (action == deleteSel) {
        deleteSignalNodes(targets);
    } else if (action == limitSel) {
        const int current = _model->signalStore().maxPointsOf(targets.first()->plotData->getId());
        bool ok = false;
        const int value = QInputDialog::getInt(_treeView, "设置数据上限",
            "每路信号最多保留的数据点数：", current, 1, 100000000, 1, &ok);
        if (ok) {
            for (TreeNode* node : targets) {
                _model->signalStore().setMaxPointsOf(node->plotData->getId(), value);
            }
        }
    } else if (action == clearAll) {
        clearSignalNodes(allNodes);
    } else if (action == deleteAll) {
        deleteSignalNodes(allNodes);
    } else if (action == limitAll) {
        bool ok = false;
        const int value = QInputDialog::getInt(_treeView, "设置默认数据上限",
            "新建信号默认保留的数据点数：", _model->signalStore().defaultMaxPoints(),
            1, 100000000, 1, &ok);
        if (ok) {
            _model->signalStore().setDefaultMaxPoints(value);
        }
    }
}
