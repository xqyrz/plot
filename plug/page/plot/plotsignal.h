//
// 信号与序号管理模块：负责信号 ID 规则、FIFO 有界数据缓冲、O(1) 范围缓存，
// 与 Qt 视图/绘图层解耦，可独立复用与测试。
//

#ifndef PLOT_PLOTSIGNAL_H
#define PLOT_PLOTSIGNAL_H

#include <QColor>
#include <QHash>
#include <QObject>
#include <QSharedPointer>
#include <QString>
#include <cstdint>
#include <deque>
#include "qcustomplot/qcustomplot.h"

namespace PLOT {

// 信号 ID 规则：bit63 保留给派生的频率信号，避免与上游信号位域冲突
struct SignalKey {
    static constexpr uint64_t FreqFlag = 1ULL << 63;
    static bool isFreq(uint64_t id) { return (id & FreqFlag) != 0; }
    static uint64_t freqId(uint64_t id) { return id | FreqFlag; }
    static uint64_t mainId(uint64_t id) { return id & ~FreqFlag; }
    static uint64_t pairId(uint64_t id) { return isFreq(id) ? mainId(id) : freqId(id); }
};

// 有界 FIFO 数据缓冲：达到上限后移除最早数据再插入最新数据；
// 最小值/最大值下标通过单调双端队列维护，范围查询 O(1)，插入/淘汰均摊 O(1)。
class SignalBuffer {
public:
    static constexpr int kDefaultMaxPoints = 100000;

    explicit SignalBuffer(int maxPoints = kDefaultMaxPoints,
                          QSharedPointer<QCPGraphDataContainer> existing = nullptr);

    void setMaxPoints(int maxPoints);
    int maxPoints() const { return m_maxPoints; }

    void append(double key, double value);
    void clear();

    int size() const { return m_data->size(); }
    bool isEmpty() const { return m_data->isEmpty(); }
    const QSharedPointer<QCPGraphDataContainer>& container() const { return m_data; }

    QCPGraphData pointAt(int index) const;
    double lastKey() const;
    double lastValue() const;
    // 与原有“频率”列语义一致：最近两个采样点的时间差
    double keyDelta() const;

    // O(1) 查询当前全部数据的键/值范围，成功返回 true
    bool range(QCPRange& keyRange, QCPRange& valueRange) const;

private:
    void evictOverflow();
    void pushMonotonic(std::deque<uint64_t>& dq, uint64_t seq, double value, bool keepMin);
    void pruneMonotonic(std::deque<uint64_t>& dq);
    void rebuildMonotonic();

    QSharedPointer<QCPGraphDataContainer> m_data;
    int m_maxPoints;
    uint64_t m_seqBase = 0;  // 容器下标 0 对应的全局序号
    std::deque<uint64_t> m_minSeq;
    std::deque<uint64_t> m_maxSeq;
};

struct SignalInfo {
    uint64_t id = 0;
    QString name;
    int group = 0;                 // 0 = 主信号组，1 = freq 组
    QColor color;
    bool visible = true;
    SignalBuffer buffer;

    SignalInfo(uint64_t id_, const QString& name_, int group_,
               const QColor& color_, bool visible_, int maxPoints,
               QSharedPointer<QCPGraphDataContainer> existing = nullptr)
        : id(id_), name(name_), group(group_), color(color_), visible(visible_),
          buffer(maxPoints, existing) {}
};

// 信号仓库：唯一持有所有信号元数据与数据缓冲；
// 通过信号通知模型层同步行，避免视图与数据层互相依赖。
class SignalStore : public QObject {
    Q_OBJECT
public:
    explicit SignalStore(QObject* parent = nullptr);
    ~SignalStore() override;

    int defaultMaxPoints() const { return m_defaultMaxPoints; }
    void setDefaultMaxPoints(int maxPoints);
    int maxPointsOf(uint64_t id) const;
    void setMaxPointsOf(uint64_t id, int maxPoints);

    bool contains(uint64_t id) const { return m_signals.contains(id); }
    SignalInfo* find(uint64_t id) const { return m_signals.value(id, nullptr); }
    QList<SignalInfo*> signalList() const { return m_signals.values(); }
    int count() const { return m_signals.size(); }

    // 已存在则返回原信号；不存在则创建（可接管外部传入的容器以兼容既有 API）
    SignalInfo* ensure(uint64_t id, const QString& name, int group,
                       const QColor& color, bool visible = true,
                       QSharedPointer<QCPGraphDataContainer> existing = nullptr);

    // 仅移除指定 id 的信号，不影响自动生成规则
    bool remove(uint64_t id);
    void clearData(uint64_t id);
    void clearAllData();

    // 按原规则追加一个采样：确保主信号与派生频率信号存在，更新两条缓冲
    void appendSample(uint64_t id, const QString& name, double time, double value,
                      const QColor& mainColor = QColor(),
                      const QColor& freqColor = QColor());

signals:
    void signalAdded(uint64_t id);
    void signalRemoved(uint64_t id);
    void dataCleared(uint64_t id);
    void dataAppended(uint64_t id);

private:
    int m_defaultMaxPoints = SignalBuffer::kDefaultMaxPoints;
    QHash<uint64_t, SignalInfo*> m_signals;
};

} // namespace PLOT

#endif // PLOT_PLOTSIGNAL_H
