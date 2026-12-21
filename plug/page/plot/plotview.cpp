//
// Created by 25137 on 25-9-27.
//

 #include "plotview.h"
#include <QSettings>
#include <QSplitter>
#include <QVBoxLayout>
#include <QComboBox>
#include <QToolBar>


#include "plottree.h"
#include "plotcustom.h"
PlotView::PlotView(QWidget* parent) :
    PageBase(parent), _graphView(new PlotCustom(ui())),
    _treeView(new PlotTree(ui())), _toolBar(new QToolBar(ui())), _modleComboBox(new QComboBox(ui())),
    _xSpinBox(new QSpinBox(ui())), _xCheckBox(new QCheckBox(ui())), _model(new PlotModel(ui()))
{
    ui()->setParent(parent);
    ui()->setObjectName("Plot");

    m_inputPorts << PLUG::InputType::IN_APP_SIGNAL;

    QSettings settings(PLOT::PLOT_COMPANY, PLOT::PLOT_PRODUCT);
    plotType = (PLOT::PlotType)settings.value("Plot/plotType", PLOT::TYPE_oneXoneY).toInt();
    initUI();
    initConnect();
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
    _graphView->clear();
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
    // connect(_graphView,&PlotCustom::pressedPlot,_treeView,&PlotTree::set)
    connect(_model, &QAbstractItemModel::dataChanged, this, [this]() { _graphView->resetUI(); });
}
TreeNode* PlotView::getPlotData(uint64_t id)
{
    return  _model->getNode(id);
}

void PlotView::addSignalData(const PLUG::_SIGNALS& _signal)
{
    auto node = _model->getNode(_signal.id);
    if (!node) {
        auto d = QSharedPointer<QCPGraphDataContainer>::create();
        auto d2 = QSharedPointer<QCPGraphDataContainer>::create();
        // QMetaObject::invokeMethod(
        //         this,
        //         "add_plotData", // 必须是 QObject slots 函数
        //         Qt::AutoConnection, // TODO:线程安全
        //         Q_ARG(uint64_t, _signal.id),
        //         Q_ARG(QSharedPointer<QCPGraphDataContainer>&, d),
        //         Q_ARG(QString, QString::fromStdString(_signal.name))
        //     );
        this->add_plotData(_signal.id,d, QString::fromStdString(_signal.name));
        this->add_plotData(_signal.id|2,d2, QString::fromStdString(_signal.name)+"_feq",1);
        node = _model->getNode(_signal.id);

        if (!node) {
            qCritical() << "add_plotData failed:" << QString::fromStdString(_signal.name);
            return;
        }
        auto fre_node = _model->getNode(_signal.id|2);
        fre_node->plotData->setVisible(false);
        node->plotData->setVisible(true);
    }
    node->plotData->getData()->add(QCPGraphData((_signal.time), _signal.value));
    auto fre_node = _model->getNode(_signal.id|2);
    fre_node->plotData->getData()->add(
        QCPGraphData((_signal.time )
            ,node->plotData->getFreq()
            )
        );

}
void PlotView::onlyPlot(bool show)
{
    m_splitter->setStretchFactor(1,0);
    return;
    if (show)
    {
        _xCheckBox->setChecked(false);
        m_splitter->setStretchFactor(0, 1);
       // _toolBar->setVisible(false);
    }
    else
    {
        _xCheckBox->setChecked(true);
       // _treeView->setVisible(true);
       // _toolBar->setVisible(true);
    }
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
    return nullptr;
}
const char* PlotView::getSlot(int index) const
{
   switch (index)
   {
   case 1:
       //qDebug()<<"SLOT(addSignalData(const QList<IOAPP::SIGNALS>&))";
       return SLOT(_addSignalData(const QList<IOAPP::SIGNALS>&));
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
	_graphView->resetUI(_model);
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
	if (type != plotType) {
		plotType = type;
		emit plotTypeChanged(plotType);
	}
}


