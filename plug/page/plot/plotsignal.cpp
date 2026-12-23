//
// 信号与序号管理模块实现
//

#include "plotsignal.h"
#include <algorithm>

namespace PLOT {

SignalBuffer::SignalBuffer(int maxPoints, QSharedPointer<QCPGraphDataContainer> existing)
    : m_data(existing ? existing : QSharedPointer<QCPGraphDataContainer>::create())
    , m_maxPoints(std::max(1, maxPoints))
{
    rebuildMonotonic();
}

void SignalBuffer::setMaxPoints(int maxPoints)
{
    m_maxPoints = std::max(1, maxPoints);
    evictOverflow();
}

void SignalBuffer::clear()
{
    m_data->clear();
    m_seqBase = 0;
    m_minSeq.clear();
    m_maxSeq.clear();
}

void SignalBuffer::pushMonotonic(std::deque<uint64_t>& dq, uint64_t seq,
                                 double value, bool keepMin)
{
    while (!dq.empty()) {
        const uint64_t lastSeq = dq.back();
        const double lastValue = m_data->at(static_cast<int>(lastSeq - m_seqBase))->value;
        const bool dominated = keepMin ? (lastValue >= value) : (lastValue <= value);
        if (!dominated) break;
        dq.pop_back();
    }
    dq.push_back(seq);
}

void SignalBuffer::pruneMonotonic(std::deque<uint64_t>& dq)
{
    while (!dq.empty() && dq.front() < m_seqBase) {
        dq.pop_front();
    }
}

void SignalBuffer::rebuildMonotonic()
{
    m_minSeq.clear();
    m_maxSeq.clear();
    const int n = m_data->size();
    for (int i = 0; i < n; ++i) {
        const uint64_t seq = m_seqBase + static_cast<uint64_t>(i);
        const double value = m_data->at(i)->value;
        pushMonotonic(m_minSeq, seq, value, true);
        pushMonotonic(m_maxSeq, seq, value, false);
    }
}

void SignalBuffer::evictOverflow()
{
    const int n = m_data->size();
    if (n < m_maxPoints) {
        return;
    }
    // 需要淘汰的点数（插入新点后总数不超过 m_maxPoints）
    const int excess = n - (m_maxPoints - 1);
    const double cutKey = m_data->at(excess)->key;
    m_data->removeBefore(cutKey);
    // 重复时间戳时 removeBefore 可能淘汰不足，按 key 精确清除剩余前端点
    if (m_data->size() >= m_maxPoints && !m_data->isEmpty()
        && m_data->at(0)->key == cutKey) {
        m_data->remove(cutKey);
    }
    const int removed = n - m_data->size();
    m_seqBase += static_cast<uint64_t>(std::max(0, removed));
    pruneMonotonic(m_minSeq);
    pruneMonotonic(m_maxSeq);
}

void SignalBuffer::append(double key, double value)
{
    evictOverflow();
    const uint64_t seq = m_seqBase + static_cast<uint64_t>(m_data->size());
    m_data->add(QCPGraphData(key, value));
    pushMonotonic(m_minSeq, seq, value, true);
    pushMonotonic(m_maxSeq, seq, value, false);
}

QCPGraphData SignalBuffer::pointAt(int index) const
{
    if (index < 0 || index >= m_data->size()) {
        return QCPGraphData();
    }
    return *m_data->at(index);
}

double SignalBuffer::lastKey() const
{
    if (m_data->isEmpty()) return 0.0;
    return m_data->at(m_data->size() - 1)->key;
}

double SignalBuffer::lastValue() const
{
    if (m_data->isEmpty()) return 0.0;
    return m_data->at(m_data->size() - 1)->value;
}

double SignalBuffer::keyDelta() const
{
    const int n = m_data->size();
    if (n < 2) return -1.0;
    return m_data->at(n - 1)->key - m_data->at(n - 2)->key;
}

bool SignalBuffer::range(QCPRange& keyRange, QCPRange& valueRange) const
{
    if (m_data->isEmpty()) return false;
    if (m_minSeq.empty() || m_maxSeq.empty()) {
        const_cast<SignalBuffer*>(this)->rebuildMonotonic();
    }
    keyRange.lower = m_data->at(0)->key;
    keyRange.upper = m_data->at(m_data->size() - 1)->key;
    valueRange.lower = m_data->at(static_cast<int>(m_minSeq.front() - m_seqBase))->value;
    valueRange.upper = m_data->at(static_cast<int>(m_maxSeq.front() - m_seqBase))->value;
    return true;
}

// ------------------------------------------------------------------

SignalStore::SignalStore(QObject* parent) : QObject(parent) {}

SignalStore::~SignalStore()
{
    qDeleteAll(m_signals);
    m_signals.clear();
}

void SignalStore::setDefaultMaxPoints(int maxPoints)
{
    m_defaultMaxPoints = std::max(1, maxPoints);
    for (SignalInfo* sig : m_signals) {
        sig->buffer.setMaxPoints(m_defaultMaxPoints);
    }
}

int SignalStore::maxPointsOf(uint64_t id) const
{
    if (SignalInfo* sig = find(id)) return sig->buffer.maxPoints();
    return m_defaultMaxPoints;
}

void SignalStore::setMaxPointsOf(uint64_t id, int maxPoints)
{
    if (SignalInfo* sig = find(id)) {
        sig->buffer.setMaxPoints(maxPoints);
    }
}

SignalInfo* SignalStore::ensure(uint64_t id, const QString& name, int group,
                                const QColor& color, bool visible,
                                QSharedPointer<QCPGraphDataContainer> existing)
{
    if (SignalInfo* sig = find(id)) {
        return sig;
    }
    auto* sig = new SignalInfo(id, name, group, color, visible, m_defaultMaxPoints, existing);
    m_signals.insert(id, sig);
    emit signalAdded(id);
    return sig;
}

bool SignalStore::remove(uint64_t id)
{
    if (SignalInfo* sig = m_signals.take(id)) {
        delete sig;
        emit signalRemoved(id);
        return true;
    }
    return false;
}

void SignalStore::clearData(uint64_t id)
{
    if (SignalInfo* sig = find(id)) {
        sig->buffer.clear();
        emit dataCleared(id);
    }
}

void SignalStore::clearAllData()
{
    for (SignalInfo* sig : m_signals) {
        sig->buffer.clear();
        emit dataCleared(sig->id);
    }
}

void SignalStore::appendSample(uint64_t id, const QString& name, double time,
                               double value, const QColor& mainColor,
                               const QColor& freqColor)
{
    SignalInfo* main = ensure(id, name, 0, mainColor, true);
    SignalInfo* freq = ensure(SignalKey::freqId(id), name + "_feq", 1, freqColor, false);
    main->buffer.append(time, value);
    freq->buffer.append(time, main->buffer.keyDelta());
    emit dataAppended(main->id);
    emit dataAppended(freq->id);
}

} // namespace PLOT
