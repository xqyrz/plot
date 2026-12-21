//
// Created by x on 2025/9/24.
//

#ifndef _AXFMODEL_H
#define _AXFMODEL_H

#include <QAbstractItemModel>
#include <QVector>
#include <QStringList>
#include <cstdint>
#include <axfmemory.h>   // 由 binfile::binfile 的 PUBLIC include 提供（lib/hex）

class DwarfApp;

// 树节点类型：文件分组 / 变量 / 结构体成员（数组元素）
enum class AxfNodeType {
    FileGroup,  // 顶层：按源文件分组
    Variable,   // 变量行
    Member,     // 结构体/联合体成员 或 数组元素
};

// 8 字节通用值联合体：兼容 uint64/int64/double/float/uint32[2]/uint8[8] 等基本类型。
// 小端布局：value.u8[0] 对应最低地址字节；节点只有 1 字节时只 u8[0] 有效。
union AxfValue
{
    uint64_t  u64;
    int64_t   i64;
    double    dbl;
    uint32_t  u32[2];
    int32_t   i32[2];
    float     flt[2];
    uint16_t  u16[4];
    int16_t   i16[4];
    uint8_t   u8[8];
    int8_t    i8[8];
};

struct AxfNode
{
    AxfNodeType  type = AxfNodeType::Variable;
    QString      name;      // Name 列
    QString      typeName;  // Type 列
    qulonglong   size = 0;      // Size 列
    qulonglong   address = 0;   // Address 列
    bool         checkable = false; //delete
    bool         checked   = false;
    bool         visible   = true;  // 过滤后是否可见（由 applyFilter 计算）
    AxfNode*     parent = nullptr;
    QVector<AxfNode*> children;

    // 节点携带的值：从内存镜像按 address/size 读出后写入，按 size 决定有效字节数。
    // 只有 >= 1 且 <= 8 字节的节点才填得下；大于 8 字节请仍用 AxfMemoryImage 读取。
    AxfValue     value{};        // 小端：u8[0] 为最低地址字节
    bool         hasValue = false;
};

class AxfModel : public QAbstractItemModel
{
    Q_OBJECT
public:
    explicit AxfModel(QObject* parent = nullptr);
    ~AxfModel();

    // 加载指定 AXF 文件并重建模型
    void setFile(const QString& path);

    // 设置过滤文本：只显示 Name 或 Type 包含该文本（不区分大小写）的节点，
    // 以及它们的祖先节点。传空串清除过滤。
    void setFilterText(const  QList<QString>& text);
    QList<QString> filterText() const { return m_filterTexts; }

    QModelIndex parent(const QModelIndex&) const override;
    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;
    void addNode(AxfNode* node);

    // ===== 勾选 / 解析接口 =====
    // 获取所有被勾选的节点（叶子节点，按树序遍历顺序）
    QVector<AxfNode*> checkedNodes() const;
    // 按内存镜像解析所有勾选节点，返回每个节点对应的有意义数值
    QVector<AxfResolvedValue> resolveChecked(const AxfMemoryImage& image) const;
    // 解析单个节点；childPath 为可选的路径后缀（如数组下标路径）
    AxfResolvedValue resolveNode(AxfNode* node, const AxfMemoryImage& image,
                                 const QString& childPath = QString()) const;

    // ===== 原始内存块 -> 具名值 =====
    // 输入一段从 addr 开始的连续数据，按模型中变量的地址/类型解析出「名字 + 值」。
    // 只返回完整落在 [addr, addr + data.size()) 内的叶子节点
    // （标量变量 / 结构体成员 / 数组元素）；结果按地址升序，同地址按 size 升序，
    // 避免结构体整体与其成员重复输出。
    QVector<AxfResolvedValue> resolveMemory(uint64_t addr, const QByteArray& data) const;
    // 便捷重载：直接传内存段
    QVector<AxfResolvedValue> resolveMemory(const AxfMemorySegment& seg) const;

    // ===== 勾选节点 -> 内存段 =====
    // 把一批节点按各自 address/size 从镜像中读出字节，逐节点生成一个内存段。
    // 镜像中读不到数据的节点会被跳过；若 failed 非空，记录这些节点。
    QVector<AxfMemorySegment> toSegments(const QVector<AxfNode*>& nodes,
                                         const AxfMemoryImage& image,
                                         QVector<AxfNode*>* failed = nullptr) const;

    // 便捷：所有勾选节点 -> 内存段（等价于 toSegments(checkedNodes(), image)）
    QVector<AxfMemorySegment> checkedSegments(const AxfMemoryImage& image,
                                              QVector<AxfNode*>* failed = nullptr) const;

    // 把一批节点覆盖的地址区间合并成"单个"内存段：
    // 段 = [min(address), max(address+size))，节点未覆盖的空洞用 filler 字节填充。
    // 注意：若节点地址跨度很大会分配等于整段跨度的 QByteArray，慎用。
    AxfMemorySegment mergeToSegment(const QVector<AxfNode*>& nodes,
                                    const AxfMemoryImage& image,
                                    unsigned char filler = 0) const;

    // ===== 节点自带 value 的转换（无需再传镜像）=====
    // 把镜像中的字节按各节点 address/size 灌入节点自身的 value 联合体（小端，仅 1..8 字节节点）。
    // 返回成功灌入的节点数；失败/越界的节点 hasValue 置 false 并计入 failed。
    int loadValues(const QVector<AxfNode*>& nodes, const AxfMemoryImage& image,
                   QVector<AxfNode*>* failed = nullptr) const;
    // 便捷：所有勾选节点 -> 灌值（等价于 loadValues(checkedNodes(), image)）
    int loadCheckedValues(const AxfMemoryImage& image,
                          QVector<AxfNode*>* failed = nullptr) const;

    // 仅根据节点自身的 value 字段生成内存段：
    // 按地址升序排列，地址连续的节点合并进同一个 AxfMemorySegment；
    // 未 loadValues（hasValue=false）或 size 非 1..8 的节点会被跳过并计入 failed。
    QVector<AxfMemorySegment> segmentsFromNodeValues(const QVector<AxfNode*>& nodes,
                                                     QVector<AxfNode*>* failed = nullptr) const;
    // 便捷：所有勾选节点 -> value -> 内存段（合并连续地址）
    QVector<AxfMemorySegment> checkedSegmentsFromValues(QVector<AxfNode*>* failed = nullptr) const;

    // 判断节点是否可勾选（叶子 + 非文件组）
    static bool isCheckableNode(const AxfNode* node);
    // 生成节点完整路径名（父链 + 自身）
    static QString nodePath(const AxfNode* node);

    // ===== 勾选项配置导入 / 导出（JSON）=====
    // 这里"选中项"指 Select 列被勾选的叶子节点（checkedNodes()）。
    // 每条记录保存 path / type / address / size，重新加载 AXF 后可按路径或地址恢复。
    // 返回写入的条目数；失败返回 -1，原因写入 error。
    int exportChecked(const QString& filePath, QString* error = nullptr) const;
    // 从 JSON 配置恢复勾选状态：默认先清空当前勾选，再按配置逐项匹配。
    // 匹配规则：优先 path，找不到再用 address + size 兜底。
    // 返回成功恢复的条目数；文件/解析失败返回 -1，原因写入 error。
    int importChecked(const QString& filePath, bool clearExisting = true,
                      QString* error = nullptr);

private:
    AxfNode* nodeForIndex(const QModelIndex& index) const;
    // 由节点反查模型索引（考虑过滤后只遍历可见子节点）
    QModelIndex indexForNode(AxfNode* node) const;
    // 修改勾选状态并发出 dataChanged，视图即时刷新
    void setNodeChecked(AxfNode* node, bool checked);
    void clearNodes();
    void rebuild();

    // 递归计算 visible：节点自身或任一后代匹配 m_filterText 则可见
    void applyFilter();
    bool nodeMatches(AxfNode* node) const;
    // 可见子节点列表（rowCount/index 用）
    QVector<AxfNode*> visibleChildren(AxfNode* parent) const;

    // 递归收集勾选节点
    static void collectChecked(AxfNode* node, QVector<AxfNode*>& out);

    DwarfApp*    m_data;
    AxfNode*     m_root;
    QStringList  _header;
    QList<QString>      m_filterTexts;   // 过滤文本（空=不过滤）
    QString      m_axfPath;              // 当前 AXF 文件路径，写入配置便于追溯
};

#endif //AXF_PLOTMODEL_H
