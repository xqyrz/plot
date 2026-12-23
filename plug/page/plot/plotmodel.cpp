//
// Created by x on 2025/9/24.

#include "plotmodel.h"
#include "plotcommon.h"
#include <QIcon>
#include <QPainter>
#include <QPixmap>
/**
 *
 * @param parent
 */
PlotModel::PlotModel(QObject* parent)
    : QAbstractItemModel (parent)
{
    m_rootNode = new TreeNode(TreeNode::RootNode, "root");
    m_rootNode->append(new TreeNode(TreeNode::GroupNode, "组1"));
    m_rootNode->append(new TreeNode(TreeNode::GroupNode, "freq"));

    // 数据层变化自动同步到模型层，保持单一数据源
    connect(&m_store, &PLOT::SignalStore::signalAdded,
            this, &PlotModel::syncFromStore);
    connect(&m_store, &PLOT::SignalStore::signalRemoved,
            this, &PlotModel::removeNodeById);
    connect(&m_store, &PLOT::SignalStore::dataCleared,
            this, [this](uint64_t id) {
                if (TreeNode* node = getNode(id)) {
                    const QModelIndex idx = nodeToIndex(node);
                    if (idx.isValid()) {
                        emit dataChanged(idx, idx.sibling(idx.row(), columnCount() - 1),
                                         {Qt::DisplayRole});
                    }
                }
            });
}


TreeNode* PlotModel::add_plotData(const uint64_t id
    ,QSharedPointer<QCPGraphDataContainer>& data
    , const QString plot_name
    ,int group
    ,QString color
    ) {
    if (color.isEmpty()) {
        color = PLOT::color[size() % 16];
    }
    // 数据层负责去重、建信号与缓冲接管；模型层通过 signalAdded 自动建行
    m_store.ensure(id, plot_name, group, QColor(color), true, data);
    return getNode(id);
}

void PlotModel::syncFromStore(uint64_t id)
{
    if (getNode(id)) return;
    PLOT::SignalInfo* sig = m_store.find(id);
    if (!sig) return;

    int group = sig->group;
    if (group < 0 || group >= m_rootNode->childCount()) {
        group = 0;
    }
    TreeNode* groupNode = m_rootNode->at(group);
    const int row = groupNode->childCount();
    const QModelIndex parentIdx = nodeToIndex(groupNode);

    auto* plotData = new PlotData(sig->id, sig->buffer.container(), sig->color, sig->name, "", this);
    plotData->setVisible(sig->visible);
    auto* node = new TreeNode(plotData, sig->name);
    beginInsertRows(parentIdx, row, row);
    groupNode->append(node);
    m_idToNode.insert(id, node);
    endInsertRows();
    emit structureChanged();
    qDebug() << "PlotModel add " << QString::number(id, 16) << sig->name;
}

void PlotModel::removeNodeById(uint64_t id)
{
    TreeNode* node = m_idToNode.take(id);
    if (!node) return;
    TreeNode* parentNode = node->parent();
    if (!parentNode) return;
    const int row = parentNode->getChildren().indexOf(node);
    if (row < 0) return;
    const QModelIndex parentIdx = nodeToIndex(parentNode);
    beginRemoveRows(parentIdx, row, row);
    parentNode->removeChild(node);
    delete node;
    endRemoveRows();
    if (parentIdx.isValid()) {
        emit dataChanged(parentIdx, parentIdx, {Qt::CheckStateRole});
    }
    emit structureChanged();
}


QModelIndex PlotModel::parent(const QModelIndex & child) const {
    if (!child.isValid()) {
        return QModelIndex();  // 根节点没有父节点
    }

    // 获取子节点对应的 TreeNode
    TreeNode* childNode = static_cast<TreeNode*>(child.internalPointer());
    if (!childNode) {
        return QModelIndex();  // 安全保护
    }

    // 获取父节点
    auto parentNode = childNode->parent();
    if (!parentNode) {
        return QModelIndex();  // 没有父节点（应该是根节点）
    }

    // 如果父节点是根节点，返回无效索引
    if (parentNode == m_rootNode) {
        return QModelIndex();
    }

    // 找到父节点在其父级中的行号
    auto grandParent = parentNode->parent();
    if (!grandParent) {
        return QModelIndex();  // 安全保护
    }

    // 查找父节点在祖父节点子列表中的行号
    int row = grandParent->getChildren().indexOf(parentNode);
    if (row == -1) {
        return QModelIndex();  // 未找到，返回无效索引
    }

    // 创建父节点的索引
    return createIndex(row, 0, parentNode);
}

QModelIndex PlotModel::index(int row, int column, const QModelIndex &parent) const {
        if (!hasIndex(row, column, parent))return QModelIndex();

        if (!parent.isValid()) {//判断是不是顶层节点
            return  createIndex(row, column,m_rootNode->at(row));
        }

        auto parentItem =static_cast<TreeNode*>(parent.internalPointer());
        if (!parentItem) return QModelIndex();
        return  createIndex(row, column, parentItem->at(row));

}

int PlotModel::rowCount(const QModelIndex& parent) const
{
    if (!parent.isValid()) {
        return m_rootNode->childCount();
    }
    auto parentItem =static_cast<TreeNode*>(parent.internalPointer());
    if (parentItem) {
        return parentItem->childCount();
    }
       return 0;


}

int PlotModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    return _header.count();
}

QVariant PlotModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        return QVariant();
    }
    auto item = static_cast<TreeNode*>(index.internalPointer());
    if (!item) {
        return QVariant();
    }

    switch (role) {
        case Qt::DisplayRole:
            if (!index.parent().isValid()) {
                if (index.column()!=1) {
                    return QVariant();
                }
                return item->name;
            }
           switch (index.column()) {
            case 0:return QVariant();
            case 1:return item->plotData ? item->plotData->getName() : QVariant();
            case 2:return item->plotData ? item->plotData->getShowData() : QVariant();
            case 3:return item->plotData ? item->plotData->getFreq() : QVariant();
            default:return QVariant();
           }
        case Qt::CheckStateRole: {
                if (index.column())return QVariant();
                if (item->type == TreeNode::PlotNode) {
                    return item->plotData && item->plotData->isVisible() ? Qt::Checked : Qt::Unchecked;
                }
                else if (item->type == TreeNode::GroupNode) {
                    for (auto const& var : *item) {
                        if (var->plotData && var->plotData->isVisible()) {
                            return Qt::Checked;
                        }
                    }
                    return Qt::Unchecked;
                }
                return QVariant();
            }
        case   Qt::DecorationRole:      //NONE:X_这里可以优化
        {
            if (!index.parent().isValid()) return QVariant();
            if (index.column())return QVariant();
            if (!item->plotData) return QVariant();
            const QColor color = item->plotData->getColor();
            auto it = m_colorIcons.constFind(color.rgb());
            if (it == m_colorIcons.constEnd()) {
                QPixmap pixmap(24, 24);
                pixmap.fill(Qt::transparent);
                QPainter painter(&pixmap);
                painter.fillRect(pixmap.rect(), color);
                painter.setPen(QPen(Qt::black, 1));
                painter.drawRect(pixmap.rect().adjusted(0, 0, -1, -1));
                painter.end();
                it = m_colorIcons.insert(color.rgb(), QIcon(pixmap));
            }
            return *it;
        }
        case Qt::DecorationPropertyRole:return Qt::AlignCenter;
        case Qt::TextAlignmentRole: {
            Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter;
            return QVariant(align);
        }
            default:return QVariant();
    }

}

QVariant PlotModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
    {
        if (section < 0 || section >= _header.count()) return QVariant();
        return _header[section];
    }
    return QAbstractItemModel::headerData(section, orientation, role);
}


bool PlotModel::setData(const QModelIndex& _index, const QVariant& value, int role)
{
    switch (role) {
        case Qt::CheckStateRole: {
            if (_index.column() != 0) return false;
            auto item = static_cast<TreeNode*>(_index.internalPointer());
            if (!item) return false;
            const bool checked = static_cast<Qt::CheckState>(value.toInt()) == Qt::Checked;
            switch (item->type) {
            case TreeNode::PlotNode:
                if (item->plotData) {
                    item->plotData->setVisible(checked);
                    if (auto* sig = m_store.find(item->plotData->getId())) sig->visible = checked;
                    emit dataChanged(_index, _index, {Qt::CheckStateRole});
                }
            break;
            case TreeNode::GroupNode: {
                int row = 0;
                for (auto const& var : *item) {
                    if (var->plotData) {
                        var->plotData->setVisible(checked);
                        if (auto* sig = m_store.find(var->plotData->getId())) sig->visible = checked;
                        emit dataChanged(index(row,0,_index), index(row,0,_index), {Qt::CheckStateRole});
                    }
                    row++;
                }
                emit dataChanged(_index, _index, {Qt::CheckStateRole});
                }
                break;
            default:break;
            }
            return true;
        }
        default: return QAbstractItemModel::setData(_index, value, role);
    }
}

Qt::ItemFlags PlotModel::flags(const QModelIndex& index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    Qt::ItemFlags flags = QAbstractItemModel::flags(index);
    if (index.column() == 0)
        flags |= Qt::ItemIsUserCheckable;
    return flags;
}

int PlotModel::size() const {
    int cnt =0;
    for (auto const& group : *m_rootNode) {
        cnt += group->childCount();
    }
    return cnt;
}

TreeNode* PlotModel::getPlot(  QSharedPointer<QCPGraphDataContainer> ptr)
{
    if (ptr.isNull()) return nullptr;
    for (auto const& group : *m_rootNode) {
        for (auto const& p : *group) {
           if (p->plotData && p->plotData->getData().data() == ptr.data())
           {
               return p;
           }
        }
    }
    return nullptr;
}

 TreeNode * PlotModel::getNode(uint64_t id) const {
    return m_idToNode.value(id, nullptr);
}

bool PlotModel::clearPlotNode(TreeNode* node)
{
    if (!node || node->type != TreeNode::PlotNode || !node->plotData) {
        return false;
    }
    m_store.clearData(node->plotData->getId());
    return true;
}

bool PlotModel::removePlotNode(TreeNode* node)
{
    if (!node || node->type != TreeNode::PlotNode || !node->plotData) {
        return false;
    }
    return m_store.remove(node->plotData->getId());
}

 void PlotModel::clear()
{
    m_store.clearAllData();
}

QModelIndex PlotModel::nodeToIndex(TreeNode* node, int column) const
{
    if (!node)return QModelIndex();
    TreeNode* parentNode = node->parent();
    if (!parentNode)return QModelIndex();

    int row = -1;
    const QList<TreeNode*> siblings = parentNode->getChildren();
    for (int i = 0; i < siblings.size(); ++i) {
        if (siblings.at(i) == node) {
            row = i;
            break;
        }
    }
    if (row < 0)return QModelIndex();
    return createIndex(row, column, node);
}

bool PlotModel::setCheckedById(uint64_t id, bool checked)
{
    TreeNode* node = getNode(id);
    if (!node || node->type != TreeNode::PlotNode || !node->plotData) {
        qWarning() << "setCheckedById: node not found,id=" << QString::number(id, 16);
        return false;
    }

    node->plotData->setVisible(checked);
    if (auto* sig = m_store.find(id)) sig->visible = checked;

    QModelIndex idx = nodeToIndex(node, 0);
    if (idx.isValid()) {
        emit dataChanged(idx, idx, {Qt::CheckStateRole});
        // 父组节点的勾选状态是靠子节点算出来的，也需要刷新
        QModelIndex parentIdx = idx.parent();
        if (parentIdx.isValid())
            emit dataChanged(parentIdx, parentIdx, {Qt::CheckStateRole});
    }
    return true;
}

bool PlotModel::isCheckedById(uint64_t id) const
{
    TreeNode* node = getNode(id);
    if (!node || node->type != TreeNode::PlotNode || !node->plotData)
        return false;
    return node->plotData->isVisible();
}

int PlotModel::setAllChecked(bool checked)
{
    int cnt = 0;
    for (auto const& group : *m_rootNode) {
        for (auto const& p : *group) {
            if (!p->plotData)continue;
            p->plotData->setVisible(checked);
            if (auto* sig = m_store.find(p->plotData->getId())) sig->visible = checked;
            ++cnt;
            QModelIndex idx = nodeToIndex(p, 0);
            if (idx.isValid())
                emit dataChanged(idx, idx, {Qt::CheckStateRole});
        }
        QModelIndex groupIdx = nodeToIndex(group, 0);
        if (groupIdx.isValid())
            emit dataChanged(groupIdx, groupIdx, {Qt::CheckStateRole});
    }
    return cnt;
}
