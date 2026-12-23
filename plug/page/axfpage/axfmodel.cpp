//
// Created by 25137 on 2026/9/27.
//

#include "axfmodel.h"
#include "dwarfapp.h"
#include <QDebug>
#include <QFont>
#include <QColor>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <functional>
#include <algorithm> // sort
#include <cstring>   // memcpy / memset
#include <limits>    // numeric_limits

AxfModel::AxfModel(QObject* parent)
    : QAbstractItemModel(parent)
    , m_data(new DwarfApp())
    , m_root(new AxfNode())
    , _header({"Name", "Type", "Size", "Address", "Select"})
{
}

AxfModel::~AxfModel()
{
    clearNodes();
    delete m_root;
    delete m_data;
}

void AxfModel::clearNodes()
{
    std::function<void(AxfNode*)> rec = [&](AxfNode* n) {
        for (AxfNode* c : n->children) {
            rec(c);
        }
        n->children.clear();
        delete n;
    };
    for (AxfNode* c : m_root->children) {
        rec(c);
    }
    m_root->children.clear();
}

void AxfModel::setFile(const QString& path)
{
    m_axfPath = path;
    m_data->setFilePath(path.toStdString());
    try {
        m_data->loadFile();
    } catch (const std::exception& e) {
        qWarning() << "Failed to load DWARF file:" << e.what();
    }
    rebuild();
}

// 递归把结构体/联合体成员建成树节点（累积偏移 = 父基址 + 嵌套 offset）
static void buildMemberNodes(AxfNode* parentNode,
                             const std::vector<VarMemberInfo>& members,
                             uint64_t baseAddr)
{
    for (const auto& m : members) {
        AxfNode* mNode = new AxfNode();
        mNode->type     = AxfNodeType::Member;
        mNode->name     = QString::fromStdString(m.name);
        mNode->typeName = QString::fromStdString(m.type);
        mNode->size     = m.size;
        mNode->address  = baseAddr + m.offset;
        mNode->parent   = parentNode;
        parentNode->children.append(mNode);

        // 该成员本身是结构体/联合体 或 数组：继续递归展开其子成员
        if ((m.isStructOrUnion || m.isArray) && !m.children.empty()) {
            buildMemberNodes(mNode, m.children, baseAddr + m.offset);
        }
    }
}

void AxfModel::rebuild()
{
    beginResetModel();
    clearNodes();

    const auto& vars = m_data->globalVariables();

    // 按文件路径分组，保持源文件顺序
    QVector<QString> order;
    struct FileSlot {
        AxfNode* node;
    };
    QMap<QString, FileSlot> fileNodes;

    for (const auto& v : vars) {
        QString file = QString::fromStdString(v.filePath);
        if (file.isEmpty()) {
            file = "(unknown)";
        }
        if (!fileNodes.contains(file)) {
            AxfNode* g = new AxfNode();
            g->type = AxfNodeType::FileGroup;
            g->name = file;
            g->parent = m_root;
            m_root->children.append(g);
            fileNodes.insert(file, FileSlot{ g });
            order.append(file);
        }
    }

    for (const auto& v : vars) {
        QString file = QString::fromStdString(v.filePath);
        if (file.isEmpty()) {
            file = "(unknown)";
        }
        AxfNode* g = fileNodes[file].node;

        AxfNode* varNode = new AxfNode();
        varNode->type      = AxfNodeType::Variable;
        varNode->name      = QString::fromStdString(v.name);
        varNode->typeName  = (v.isStatic ? "static " : QString())+ QString::fromStdString(v.type);
        varNode->size      = v.size;
        varNode->address   = v.address;
        varNode->checkable = false;
        varNode->parent    = g;
        g->children.append(varNode);

        // 结构体/联合体成员（递归展开到基本类型，如 MC→Foc→Uq/Ud）
        buildMemberNodes(varNode, v.members, v.address);

        // 数组元素：子节点显示元素类型（去掉末尾的 [n] 维度）
        if (v.isArray && v.arrayCount > 0) {
            uint64_t elemSize = (v.arrayCount > 0) ? (v.size / v.arrayCount) : 0;
            QString arrType = QString::fromStdString(v.type);
            // 去掉末尾所有 [N] 维度，得到元素类型
            QString elemType = arrType;
            while (elemType.endsWith(']')) {
                int bracket = elemType.lastIndexOf('[');
                if (bracket < 0) break;
                elemType = elemType.left(bracket).trimmed();
            }
            for (uint64_t i = 0; i < v.arrayCount; ++i) {
                AxfNode* eNode = new AxfNode();
                eNode->type     = AxfNodeType::Member;
                eNode->name     = QString("%1[%2]").arg(QString::fromStdString(v.name)).arg(i);
                eNode->typeName = elemType;
                eNode->size     = elemSize;
                eNode->address  = v.address + i * elemSize;
                eNode->parent   = varNode;
                varNode->children.append(eNode);
                // 数组元素是结构体时，递归展开其成员（如 tfont32[0]→FNT成员）
                if (!v.members.empty()) {
                    buildMemberNodes(eNode, v.members, v.address + i * elemSize);
                }
            }
        }
    }

    Q_UNUSED(order);
    applyFilter();
    endResetModel();
}

// ===== 过滤 =====

bool AxfModel::nodeMatches(AxfNode* node) const
{
    if (m_filterTexts.isEmpty()) {
        return true;
    }

    QString str;
    // 匹配 Name 或 Type（不区分大小写）
    bool flag = true;
    for (auto & var:m_filterTexts)
    {
        if (var.isEmpty())continue;
        flag = false;
        if (node->name.contains(var, Qt::CaseInsensitive)
        || node->typeName.contains(var, Qt::CaseInsensitive))
        {
            return true;
        }
        for (auto& child:node->children)
        {
            if (child->name.contains(var, Qt::CaseInsensitive)
            || child->typeName.contains(var, Qt::CaseInsensitive))
            {
                return true;
            }
        }
        auto parent = node->parent;
        while (parent)
        {
           if (parent->name.contains(var, Qt::CaseInsensitive)
           || parent->typeName.contains(var, Qt::CaseInsensitive))
           {
               return true;
           }
            parent = parent->parent;
        }
    }

    return flag;
}

QVector<AxfNode*> AxfModel::visibleChildren(AxfNode* parent) const
{
    QVector<AxfNode*> out;
    if (!parent) return out;
    for (AxfNode* c : parent->children) {
        if (c->visible && nodeMatches(c)) {
            out.append(c);
        }
    }
    return out;
}

void AxfModel::applyFilter()
{
    // 自底向上计算 visible：节点自身匹配 或 任一后代匹配
    std::function<bool(AxfNode*)> rec = [&](AxfNode* n) -> bool {
        bool selfMatch = nodeMatches(n);
        bool childMatch = false;
        for (AxfNode* c : n->children) {
            if (rec(c)) {
                childMatch = true;
            }
        }
        n->visible = selfMatch || childMatch;
        return n->visible;
    };
    rec(m_root);
}

void AxfModel::setFilterText(const  QList<QString>& text)
{
    beginResetModel();
    m_filterTexts = text;
    applyFilter();
    endResetModel();
}

AxfNode* AxfModel::nodeForIndex(const QModelIndex& index) const
{
    if (!index.isValid()) {
        return m_root;
    }
    return static_cast<AxfNode*>(index.internalPointer());
}

QModelIndex AxfModel::parent(const QModelIndex& index) const
{
    if (!index.isValid()) {
        return {};
    }
    AxfNode* node = nodeForIndex(index);
    AxfNode* p = node->parent;
    if (!p || p == m_root) {
        return {};
    }
    // 计算在可见兄弟中的行号
    int row = 0;
    if (p->parent) {
        int idx = 0;
        for (AxfNode* c : p->parent->children) {
            if (c == p) break;
            if (c->visible) ++idx;
        }
        row = idx;
    }
    return createIndex(row, 0, p);
}

QModelIndex AxfModel::index(int row, int column, const QModelIndex& parent) const
{
    if (!hasIndex(row, column, parent)) {
        return {};
    }
    AxfNode* p = nodeForIndex(parent);
    QVector<AxfNode*> vc = visibleChildren(p);
    if (row < 0 || row >= vc.size()) {
        return {};
    }
    return createIndex(row, column, vc[row]);
}

int AxfModel::rowCount(const QModelIndex& parent) const
{
    AxfNode* node = nodeForIndex(parent);
    if (!node) return 0;

    return visibleChildren(node).size();
}

int AxfModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    return _header.count();
}

QVariant AxfModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        return {};
    }
    AxfNode* node = nodeForIndex(index);
    if (!node) {
        return {};
    }
    int col = index.column();

    if (role == Qt::DisplayRole) {
        switch (col) {
            case 0:
              if (node->type == AxfNodeType::FileGroup)
              {
                  return node->name.split('/').last().split('\\').last();
              }
            else
            {
                return node->name;
            }
            case 1: return node->typeName;
            case 2: return node->size ? QString::number(node->size) : QString();
            case 3: return node->address ? QString("0x%1").arg(node->address, 0, 16) : QString();
            case 4:
            default:
            return QString();
        }
    } else if (role == Qt::CheckStateRole) {
        if (col == 4 && isCheckableNode(node)) {
            return node->checked ? Qt::Checked : Qt::Unchecked;
        }
    } else if (role == Qt::TextAlignmentRole) {
        //if (col == 2 || col == 3) {
            return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
      // }
    } else if (role == Qt::FontRole) {
        if (node->type == AxfNodeType::FileGroup) {
            QFont f;
            f.setBold(true);
            return f;
        }
    } else if (role == Qt::ForegroundRole) {
        if (node->type == AxfNodeType::FileGroup) {
            return QColor(Qt::darkBlue);
        }
    }
    return {};
}

QVariant AxfModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole) {
        return _header.value(section);
    }
    return QAbstractItemModel::headerData(section, orientation, role);
}

Qt::ItemFlags AxfModel::flags(const QModelIndex& index) const
{
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    AxfNode* node = nodeForIndex(index);
    if (node && isCheckableNode(node) && index.column() == 4) {
        f |= Qt::ItemIsUserCheckable;
    }
    return f;
}

bool AxfModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (!index.isValid()) {
        return false;
    }
    AxfNode* node = nodeForIndex(index);
    if (!node) {
        return false;
    }
    if (role == Qt::CheckStateRole && index.column() == 4 && isCheckableNode(node)) {
        node->checked = (value.toInt() == Qt::Checked);
        emit dataChanged(index, index, { Qt::CheckStateRole });
        return true;
    }
    return QAbstractItemModel::setData(index, value, role);
}
void AxfModel::addNode(AxfNode* node)
{
    Q_UNUSED(node);
}

// ===== 勾选 / 解析接口 =====

bool AxfModel::isCheckableNode(const AxfNode* node)
{
    return node
        && node->type != AxfNodeType::FileGroup
        && node->children.isEmpty();
}

void AxfModel::collectChecked(AxfNode* node, QVector<AxfNode*>& out)
{
    if (!node) return;
    if (node != nullptr && isCheckableNode(node) && node->checked) {
        out.append(node);
    }
    for (AxfNode* c : node->children) {
        collectChecked(c, out);
    }
}

QVector<AxfNode*> AxfModel::checkedNodes() const
{
    QVector<AxfNode*> out;
    collectChecked(m_root, out);
    return out;
}

QString AxfModel::nodePath(const AxfNode* node)
{
    if (!node) return QString();
    QStringList parts;
    const AxfNode* cur = node;
    while (cur && cur->type != AxfNodeType::FileGroup) {
        parts.prepend(cur->name);
        cur = cur->parent;
    }
    return parts.join(".");
}

// 依据 C 类型名与小端原始字节解析出有符号/无符号整数、浮点、bool、字符等
static AxfResolvedValue parseValue(AxfNode* node, const AxfMemoryImage& image,
                                   const QString& childPath)
{
    AxfResolvedValue r;
    r.name     = AxfModel::nodePath(node);
    r.typeName = node->typeName;
    r.address  = node->address;
    r.size     = node->size;
    if (!childPath.isEmpty()) {
        r.name += childPath;
    }

    if (node->size == 0 || node->address == 0) {
        r.status  = AxfResolvedValue::Status::InvalidNode;
        r.message = QStringLiteral("无效节点：地址或大小为 0");
        return r;
    }

    QByteArray raw;
    if (!image.read(node->address, node->size, raw)) {
        r.status  = AxfResolvedValue::Status::NoMemory;
        r.message = QStringLiteral("内存镜像中不存在地址 0x%1 处 %2 字节")
                        .arg(node->address, 0, 16).arg(node->size);
        return r;
    }
    r.rawBytes = raw;

    // 规整类型名：去掉 static 前缀、去空白
    QString type = node->typeName.trimmed();
    if (type.startsWith("static ")) {
        type = type.mid(7).trimmed();
    }
    const QString lt = type.toLower();

    auto asU64 = [&]() -> quint64 {
        quint64 v = 0;
        const int n = qMin<int>(raw.size(), 8);
        // 小端：低地址字节放低位
        for (int i = 0; i < n; ++i) {
            v |= (static_cast<quint64>(static_cast<uchar>(raw.at(i))) << (8 * i));
        }
        return v;
    };

    // 浮点
    if (lt.contains("float") || lt.contains("double")) {
        if (node->size == 4) {
            quint32 bits = static_cast<quint32>(asU64());
            float f = 0.0f;
            std::memcpy(&f, &bits, sizeof(f));
            r.value  = f;
            r.status = AxfResolvedValue::Status::Ok;
            return r;
        }
        if (node->size == 8) {
            quint64 bits = asU64();
            double d = 0.0;
            std::memcpy(&d, &bits, sizeof(d));
            r.value  = d;
            r.status = AxfResolvedValue::Status::Ok;
            return r;
        }
    }

    // bool
    if (lt == "bool") {
        const bool b = (asU64() != 0);
        r.value  = b ;
        r.status = AxfResolvedValue::Status::Ok;
        return r;
    }

    // 字符（char / signed char / unsigned char，宽度 1）
    if ((lt.contains("char") || lt == "byte" || lt == "uint8_t") && node->size == 1) {
        const uchar c = static_cast<uchar>(asU64());
        QString ch;
        if (c >= 0x20 && c < 0x7f) {
            ch = QString("'%1' ").arg(static_cast<char>(c));
        }
        r.value  = -1;//ch + QString("0x%1 (%2)").arg(c, 2, 16, QChar('0')).arg(c);
        r.status = AxfResolvedValue::Status::Ok;
        return r;
    }

    // 指针类型：以十六进制地址显示
    if (type.contains('*')) {
        r.value  = asU64();//QString("0x%1").arg(asU64(), 0, 16);
        r.status = AxfResolvedValue::Status::Ok;
        return r;
    }

    // 整数：判断有无符号
    const bool isUnsigned = lt.contains("unsigned") || lt.startsWith("uint")
                          || lt.contains("size_t") || lt.contains("u32")
                          || lt.contains("u16") || lt.contains("u8");
    const quint64 u = asU64();
    if (isUnsigned) {
        r.value = u;//QString("%1 (0x%2)").arg(u).arg(u, 0, 16);
    } else {
        qint64 sv = 0;
        switch (node->size) {
            case 1: sv = static_cast<qint8>(static_cast<uchar>(u)); break;
            case 2: sv = static_cast<qint16>(static_cast<ushort>(u)); break;
            case 4: sv = static_cast<qint32>(static_cast<uint>(u)); break;
            case 8: sv = static_cast<qint64>(u); break;
            default: sv = static_cast<qint64>(u); break;
        }
        r.value = u;//QString("%1 (0x%2)").arg(sv).arg(u, 0, 16);
    }
    r.status = AxfResolvedValue::Status::Ok;
    return r;
}

AxfResolvedValue AxfModel::resolveNode(AxfNode* node, const AxfMemoryImage& image,
                                       const QString& childPath) const
{
    if (!node) {
        AxfResolvedValue r;
        r.status  = AxfResolvedValue::Status::InvalidNode;
        r.message = QStringLiteral("空节点");
        return r;
    }
    return parseValue(node, image, childPath);
}

QVector<AxfResolvedValue> AxfModel::resolveChecked(const AxfMemoryImage& image) const
{
    QVector<AxfResolvedValue> result;
    const QVector<AxfNode*> nodes = checkedNodes();
    result.reserve(nodes.size());
    for (AxfNode* node : nodes) {
        result.append(parseValue(node, image, QString()));
    }
    return result;
}

// ===== 原始内存块 -> 具名值 =====

QVector<AxfResolvedValue> AxfModel::resolveMemory(uint64_t addr, const QByteArray& data) const
{
    QVector<AxfResolvedValue> result;
    if (data.isEmpty()) {
        return result;
    }

    const quint64 dataSize = static_cast<quint64>(data.size());
    const quint64 endAddr  = addr + dataSize;
    if (endAddr < addr) {   // 地址溢出保护
        return result;
    }

    AxfMemoryImage image;
    image.addSegment(addr, data);

    // 收集完整落在本段内的叶子节点；用减法避免 address + size 溢出
    QVector<AxfNode*> nodes;
    std::function<void(AxfNode*)> rec = [&](AxfNode* n) {
        if (!n) return;
        if (isCheckableNode(n) && n->size > 0 && n->address >= addr) {
            const quint64 sz = n->size;
            if (sz <= dataSize && n->address - addr <= dataSize - sz) {
                nodes.append(n);
            }
        }
        for (AxfNode* c : n->children) {
            rec(c);
        }
    };
    rec(m_root);

    std::sort(nodes.begin(), nodes.end(), [](AxfNode* a, AxfNode* b) {
        if (a->address != b->address) return a->address < b->address;
        return a->size < b->size;
    });

    result.reserve(nodes.size());
    for (AxfNode* node : nodes) {
        result.append(parseValue(node, image, QString()));
    }
    return result;
}

QVector<AxfResolvedValue> AxfModel::resolveMemory(const AxfMemorySegment& seg) const
{
    return resolveMemory(seg.start(), seg.data());
}

// ===== 勾选节点 -> 内存段 =====

QVector<AxfMemorySegment> AxfModel::toSegments(const QVector<AxfNode*>& nodes,
                                               const AxfMemoryImage& image,
                                               QVector<AxfNode*>* failed) const
{
    QVector<AxfMemorySegment> segs;
    segs.reserve(nodes.size());
    for (AxfNode* node : nodes) {
        if (!node || node->size == 0) {
            if (failed) failed->append(node);
            continue;
        }
        QByteArray bytes;
        if (image.read(node->address, node->size, bytes)) {
            segs.append(AxfMemorySegment(node->address, bytes));
        } else if (failed) {
            failed->append(node);
        }
    }
    return segs;
}

QVector<AxfMemorySegment> AxfModel::checkedSegments(const AxfMemoryImage& image,
                                                    QVector<AxfNode*>* failed) const
{
    return toSegments(checkedNodes(), image, failed);
}

AxfMemorySegment AxfModel::mergeToSegment(const QVector<AxfNode*>& nodes,
                                          const AxfMemoryImage& image,
                                          unsigned char filler) const
{
    // 求覆盖区间 [minAddr, maxEnd)
    quint64 minAddr = 0, maxEnd = 0;
    bool hasValid = false;
    for (AxfNode* node : nodes) {
        if (!node || node->size == 0) continue;
        const quint64 a = node->address;
        const quint64 e = a + node->size;
        if (!hasValid) {
            minAddr = a; maxEnd = e; hasValid = true;
        } else {
            if (a < minAddr) minAddr = a;
            if (e > maxEnd) maxEnd = e;
        }
    }
    if (!hasValid || maxEnd <= minAddr) {
        return AxfMemorySegment();
    }

    const quint64 span = maxEnd - minAddr;
    // QByteArray 以 int 为长度，防止跨度过大导致溢出/巨额分配
    if (span > static_cast<quint64>(std::numeric_limits<int>::max())) {
        return AxfMemorySegment();
    }

    QByteArray merged(static_cast<int>(span), static_cast<char>(filler));
    for (AxfNode* node : nodes) {
        if (!node || node->size == 0 || node->address < minAddr) continue;
        QByteArray bytes;
        if (!image.read(node->address, node->size, bytes)) continue;
        const int off = static_cast<int>(node->address - minAddr);
        if (off >= 0 && off + bytes.size() <= merged.size()) {
            std::memcpy(merged.data() + off, bytes.constData(), static_cast<size_t>(bytes.size()));
        }
    }
    return AxfMemorySegment(minAddr, merged);
}

// ===== 节点自带 value 的转换 =====

int AxfModel::loadValues(const QVector<AxfNode*>& nodes, const AxfMemoryImage& image,
                         QVector<AxfNode*>* failed) const
{
    int ok = 0;
    for (AxfNode* node : nodes) {
        node->hasValue = false;
        const quint64 sz = node ? node->size : 0;
        if (!node || sz == 0 || sz > sizeof(AxfValue)) {
            if (failed) failed->append(node);
            continue;
        }
        QByteArray bytes;
        if (!image.read(node->address, sz, bytes) || bytes.size() != static_cast<int>(sz)) {
            if (failed) failed->append(node);
            continue;
        }
        // value 联合体按小端存放：镜像读出的字节本来就是低地址在前，直接 memcpy 到 u8[0..]
        std::memset(&node->value, 0, sizeof(AxfValue));
        std::memcpy(&node->value, bytes.constData(), static_cast<size_t>(sz));
        node->hasValue = true;
        ++ok;
    }
    return ok;
}

int AxfModel::loadCheckedValues(const AxfMemoryImage& image, QVector<AxfNode*>* failed) const
{
    return loadValues(checkedNodes(), image, failed);
}
#include <QString>
QVector<AxfMemorySegment> AxfModel::segmentsFromNodeValues(const QVector<AxfNode*>& nodes,
                                                           QVector<AxfNode*>* failed) const
{
    struct Item { quint64 addr; quint64 size; QByteArray bytes; };
    QVector<Item> items;
    items.reserve(nodes.size());
    for (AxfNode* node : nodes) {
        qDebug()<<"node:"<<QString::number(node->address,16)<<node->name;
        const quint64 sz = node ? node->size : 0;
        if (!node  || sz == 0) {
            if (failed) failed->append(node);
            continue;
        }
        Item it;
        it.addr  = node->address;
        it.size  = sz;
        it.bytes = QByteArray(reinterpret_cast<const char*>(&node->value), static_cast<int>(sz));
        items.append(it);
    }
    if (items.isEmpty()) {
        return {};
    }

    // 按起始地址升序
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return a.addr < b.addr;
    });

    QVector<AxfMemorySegment> segs;
    quint64 curStart = items.first().addr;
    quint64 curEnd   = curStart;
    QByteArray cur;

    auto flush = [&]() {
        if (!cur.isEmpty()) {
            segs.append(AxfMemorySegment(curStart, cur));
        }
        cur.clear();
    };

    for (const Item& it : items) {
        if (cur.isEmpty()) {
            curStart = it.addr;
            curEnd   = it.addr;
        } else if (it.addr != curEnd) {
            // 地址不连续：封口，另起一段
            flush();
            curStart = it.addr;
            curEnd   = it.addr;
        }
        // 地址连续（it.addr == curEnd）则继续追加到当前段
        cur.append(it.bytes);
        curEnd = it.addr + it.size;
    }
    flush();
    return segs;
}

QVector<AxfMemorySegment> AxfModel::checkedSegmentsFromValues(QVector<AxfNode*>* failed) const
{
    return segmentsFromNodeValues(checkedNodes(), failed);
}

// ===== 勾选项配置导入 / 导出（JSON）=====

static QString addrKey(quint64 address, qulonglong size)
{
    return QStringLiteral("0x%1/%2").arg(address, 0, 16).arg(size);
}

// 地址既兼容字符串 "0x..."（避免大地址被 JSON double 截断），也兼容数值
static quint64 jsonAddress(const QJsonValue& v, bool* ok)
{
    if (v.isString()) {
        return v.toString().trimmed().toULongLong(ok, 0);  // base 0 自动识别 0x
    }
    if (v.isDouble()) {
        if (ok) *ok = true;
        return static_cast<quint64>(v.toDouble());
    }
    if (ok) *ok = false;
    return 0;
}

QModelIndex AxfModel::indexForNode(AxfNode* node) const
{
    if (!node || node == m_root) return {};
    QVector<AxfNode*> chain;
    for (AxfNode* cur = node; cur && cur != m_root; cur = cur->parent) {
        chain.prepend(cur);
    }
    QModelIndex idx;
    AxfNode* parent = m_root;
    for (AxfNode* n : chain) {
        const QVector<AxfNode*> vc = visibleChildren(parent);
        int row = -1;
        for (int i = 0; i < vc.size(); ++i) {
            if (vc[i] == n) { row = i; break; }
        }
        if (row < 0) return {};   // 被过滤隐藏，无需刷新视图
        idx = createIndex(row, 4, n);
        parent = n;
    }
    return idx;
}

void AxfModel::setNodeChecked(AxfNode* node, bool checked)
{
    if (!node || node->checked == checked) return;
    node->checked = checked;
    const QModelIndex idx = indexForNode(node);
    if (idx.isValid()) {
        emit dataChanged(idx, idx, { Qt::CheckStateRole });
    }
}

int AxfModel::exportChecked(const QString& filePath, QString* error) const
{
    const auto fail = [error](const QString& msg) -> int {
        if (error) *error = msg;
        return -1;
    };
    if (filePath.trimmed().isEmpty()) {
        return fail(QStringLiteral("配置文件路径为空"));
    }

    const QVector<AxfNode*> nodes = checkedNodes();
    QJsonArray items;
    for (AxfNode* node : nodes) {
        if (!node) continue;
        QJsonObject item;
        item[QStringLiteral("path")]    = nodePath(node);
        item[QStringLiteral("type")]    = node->typeName;
        item[QStringLiteral("address")] = QStringLiteral("0x%1").arg(node->address, 0, 16);
        item[QStringLiteral("size")]    = static_cast<qint64>(node->size);
        items.append(item);
    }

    QJsonObject root;
    root[QStringLiteral("version")] = 1;
    root[QStringLiteral("source")]  = m_axfPath;
    root[QStringLiteral("count")]   = items.size();
    root[QStringLiteral("items")]   = items;

    const QString dir = QFileInfo(filePath).absolutePath();
    if (!dir.isEmpty() && !QDir().mkpath(dir)) {
        return fail(QStringLiteral("无法创建配置目录: %1").arg(dir));
    }

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return fail(QStringLiteral("无法写入配置文件: %1").arg(filePath));
    }
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        file.close();
        return fail(QStringLiteral("写配置文件失败: %1").arg(filePath));
    }
    file.close();
    return items.size();
}

int AxfModel::importChecked(const QString& filePath, bool clearExisting, QString* error)
{
    const auto fail = [error](const QString& msg) -> int {
        if (error) *error = msg;
        return -1;
    };

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return fail(QStringLiteral("无法读取配置文件: %1").arg(filePath));
    }
    const QByteArray raw = file.readAll();
    file.close();

    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        return fail(QStringLiteral("配置文件解析失败: %1").arg(pe.errorString()));
    }
    const QJsonArray items = doc.object().value(QStringLiteral("items")).toArray();

    // 建索引：path 优先，address+size 兜底（AXF 改过变量名时仍可恢复）
    QHash<QString, AxfNode*> byPath;
    QHash<QString, AxfNode*> byAddr;
    QVector<AxfNode*> allNodes;
    std::function<void(AxfNode*)> rec = [&](AxfNode* n) {
        if (!n) return;
        allNodes.append(n);
        if (isCheckableNode(n)) {
            byPath.insert(nodePath(n), n);
            byAddr.insert(addrKey(n->address, n->size), n);
        }
        for (AxfNode* c : n->children) {
            rec(c);
        }
    };
    rec(m_root);

    // 配置即最终状态：先清空已有勾选，再按配置恢复
    if (clearExisting) {
        for (AxfNode* n : allNodes) {
            setNodeChecked(n, false);
        }
    }

    int matched = 0;
    for (const QJsonValue& v : items) {
        if (!v.isObject()) continue;
        const QJsonObject item = v.toObject();

        AxfNode* target = nullptr;
        const QString path = item.value(QStringLiteral("path")).toString();
        if (!path.isEmpty()) {
            target = byPath.value(path, nullptr);
        }
        if (!target) {
            bool ok = false;
            const quint64 address = jsonAddress(item.value(QStringLiteral("address")), &ok);
            const qulonglong size = static_cast<qulonglong>(
                item.value(QStringLiteral("size")).toDouble());
            if (ok) {
                target = byAddr.value(addrKey(address, size), nullptr);
            }
        }
        if (!target) continue;   // 变量已不存在，跳过

        setNodeChecked(target, true);
        ++matched;
    }
    return matched;
}
