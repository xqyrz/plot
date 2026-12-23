//
// Created by x on 2025/9/24.
//

#ifndef PLOT_PLOTMODEL_H
#define PLOT_PLOTMODEL_H
#include <QAbstractItemModel>
#include <QHash>
#include <QIcon>
#include <QPointer>
#include "plotcommon.h"
#include "plotsignal.h"
#include "qcustomplot/qcustomplot.h"
#include "plotdata.h"
class TreeNode {
public:
    enum NodeType {
        RootNode,      // 根节点
        GroupNode,     // 曲线组节点
        PlotNode       // 曲线数据节点
    };

    NodeType type;
    const QString name;


     PlotData* const plotData = nullptr;  // 只有PlotNode类型才有数据

    TreeNode(NodeType t, const QString& n = "") : type(t), name(n) {}
    TreeNode(PlotData* p, const QString& n) :type(PlotNode), name(n), plotData(p) {}
    ~TreeNode() {
        qDeleteAll(children);
        delete plotData;
    }
    void append(TreeNode* node) {
       node->setparent(this);
        children.append(node);
    }
    void removeChild(TreeNode* node) {
        const int row = children.indexOf(node);
        if (row >= 0) {
            children.removeAt(row);
            node->setparent(nullptr);
        }
    }
     TreeNode* const at(int i) const{
        if (i >= 0 && i < children.size())
            return children.at(i);
        return nullptr;
    }
    int childCount() const { return children.size(); }

    QList<TreeNode*>::iterator begin() { return children.begin(); }
    QList<TreeNode*>::iterator end() { return children.end(); }
    QList<TreeNode*>::const_iterator begin() const { return children.begin(); }
    QList<TreeNode*>::const_iterator end() const { return children.end(); }

     TreeNode* parent() const { return _parent; }
    QList<TreeNode*> getChildren() const { return children; }
private:
    QList<TreeNode*> children;
     TreeNode* _parent = nullptr;
    void setparent( TreeNode* p) { _parent = p; }
};
class PlotModel: public QAbstractItemModel  {
    Q_OBJECT
public:
    explicit PlotModel(QObject* parent = nullptr);
    ~PlotModel(){delete m_rootNode;};

    QModelIndex parent(const QModelIndex&) const override;
    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
     TreeNode*  root() const { return m_rootNode; }
    TreeNode* getPlot(  QSharedPointer<QCPGraphDataContainer>);
     TreeNode* getNode(uint64_t id) const;
    void clear();

    // 底层信号仓库（数据与序号管理）
    PLOT::SignalStore& signalStore() { return m_store; }
    const PLOT::SignalStore& signalStore() const { return m_store; }

    // TreeNode* -> QModelIndex（column 默认 0）
    QModelIndex nodeToIndex(TreeNode* node, int column = 0) const;

    // 清空某个信号节点的数据缓冲
    bool clearPlotNode(TreeNode* node);
    // 仅移除某个信号节点（不禁止后续自动生成）
    bool removePlotNode(TreeNode* node);

    // 按 id 设置某个 PlotNode 的勾选状态（选中/未选中），成功返回 true
    bool setCheckedById(uint64_t id, bool checked);
    // 按 id 查询某个 PlotNode 是否选中
    bool isCheckedById(uint64_t id) const;
    // 全部 PlotNode 统一设为选中/未选中，返回影响的节点数
    int setAllChecked(bool checked);

private:
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;

    QVariant data(const QModelIndex& index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    Qt::ItemFlags flags(const QModelIndex& index) const override;
    int size() const;

    void syncFromStore(uint64_t id);
    void removeNodeById(uint64_t id);

signals:
        void chekStatusChanged(QSharedPointer<PlotData>& data);
        void structureChanged();   // 信号节点增删，通知绘图区重建
public slots:
    TreeNode* add_plotData(const uint64_t id
        , QSharedPointer<QCPGraphDataContainer>& data
        ,const QString plot_name = "plot"
        ,int group = 0
        ,QString color=""
        );

private:
    const QStringList _header = {"","名称","数据","频率"};
    TreeNode* m_rootNode;
    QHash<uint64_t, TreeNode*> m_idToNode;   // id -> PlotNode，O(1) 查找
    PLOT::SignalStore m_store;               // 数据层：唯一持有信号缓冲与 ID 规则
    mutable QHash<QRgb, QIcon> m_colorIcons; // 颜色图标缓存
};


#endif //PLOT_PLOTMODEL_H
