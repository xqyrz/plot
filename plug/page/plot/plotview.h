//
// Created by 25137 on 25-9-27.
//

#ifndef PLOTVIEW_H
#define PLOTVIEW_H
#include <QPointer>
#include <QWidget>
#include "../../../common/plug/interfacebase.h"
#include "../../../common/plug/page/pagebase.h"
#include "plotcommon.h"
#include "plotmodel.h"
#include "qcustomplot/qcustomplot.h"
class QHBoxLayout;
class QCheckBox;
class QComboBox;
class QSpinBox;
class QToolBar;
class PlotTree;
class PlotCustom;
class PlotModel;
class TreeNode;

#if defined(PLOTPAGE_LIBRARY)
#  define PLOTPAGE_EXPORT Q_DECL_EXPORT
#else
#  define PLOTPAGE_EXPORT Q_DECL_IMPORT
#endif

class PLOTPAGE_EXPORT PlotView : public PageBase
{
    Q_OBJECT
    Q_INTERFACES(PageBase)
    Q_PLUGIN_METADATA(IID PageBase_Id FILE "plot.json")
public:
    explicit PlotView(QWidget *parent=nullptr);
    ~PlotView() override;
    void expandAll()const;
    void clear();
    int getPlotType() const{return plotType;}
    void addSignalData(const PLUG::_SIGNALS& _signal);
    void onlyPlot(bool show);
    const char* getSignal(int index) const;
    const char* getSlot(int index) const;
    void showPlot(uint32_t id,bool flag);
 private:

    void initUI();
    void initConnect();
public slots:
    TreeNode* getPlotData( uint64_t id);
    TreeNode* add_plotData( uint64_t id
        , QSharedPointer<QCPGraphDataContainer>& data
        , const QString plot_name = "plot"
        ,int group = 0
        ,QString color = ""
        );
    void setCurrentPlot(int type,const QCPLayerable * item);
    void enupRang();
    void _addSignalData(const QList<PLUG::_SIGNALS>& _signals);
     void slots_IN_APP_SIGNAL(const QList<PLUG::_SIGNALS>&) override;
private slots:
    void setPlotType(int type);

signals:
    void plotTypeChanged(int type);
private:
    QPointer<PlotCustom> _graphView;
    QPointer<PlotTree> _treeView;
    QPointer<QToolBar> _toolBar;
    QPointer<QComboBox> _modleComboBox;
    QPointer<QCheckBox> _xCheckBox;
    QPointer<QSpinBox> _xSpinBox;

    QPointer<PlotModel> _model;
    int plotType;
   // double zero=0;
    static  PlotView* m_plotView;
    QSplitter * m_splitter;
private:
    Q_PROPERTY(int plotType READ getPlotType WRITE setPlotType)
};



#endif //PLOTVIEW_H
