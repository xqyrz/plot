//
// 内存段抽象：把"起始地址 + 连续字节数据"封装成段，并可由 hex/srecord/bin 文件生成。
// 由 AxfModel 加载的 DWARF 变量配置（地址/大小/类型）解析段内字节的具体数值意义。
//

#ifndef PLOT_AXFMEMORY_H
#define PLOT_AXFMEMORY_H

#ifdef HEX_MYLIB_EXPORTS
    #define AXFMEMORY_API __declspec(dllexport)
#else
    #define AXFMEMORY_API __declspec(dllimport)
#endif

#include <QByteArray>
#include <QVector>
#include <QString>
#include <QMap>
#include <cstdint>
#include <QDateTime>
// 单个连续内存段：[m_start, m_start + data.size())
class AXFMEMORY_API AxfMemorySegment
{
public:
    AxfMemorySegment() = default;
    AxfMemorySegment(quint64 start, QByteArray data);
    AxfMemorySegment(quint64 start, quint64 size);
    quint64    start() const { return m_start; }
    quint64    end() const { return m_start + static_cast<quint64>(m_data.size()); }
    quint64    size() const { return static_cast<quint64>(m_data.size()); }
    bool       isEmpty() const { return m_data.isEmpty(); }
    const QByteArray& data() const { return m_data; }
    // 更新段内数据（保持起始地址不变），用于周期读取后原地刷新
    void       setData(const QByteArray& data) { m_data = data; }
    QByteArray& mutableData() { return m_data; }

    // 该地址是否落在本段内
    bool contains(quint64 address) const;
    // 读取 [address, address+size) 的字节；成功返回 true，越界返回 false
    bool read(quint64 address, quint64 size, QByteArray& out) const;
    // 取本段中相对于 start 的偏移处字节
    uchar byteAt(quint64 address, bool* ok = nullptr) const;

    void setDateTime(QDateTime& time){m_time = time;};
    QDateTime time()const{return m_time;};
private:
    quint64   m_start = 0;
    QByteArray m_data;
    QDateTime m_time;
};

inline AxfMemorySegment::AxfMemorySegment(quint64 start, quint64 size)
    :AxfMemorySegment(start, QByteArray(static_cast<int>(size), '\0'))
{
}

// 内存镜像：由一个或多个连续段组成，统一按地址解析；字节序固定小端（目标 STM32/ARM）
class AXFMEMORY_API AxfMemoryImage
{
public:
    // 从 hex / srecord / bin 文件加载，自动识别格式。失败返回 false 并写 error。
    // baseOffset: 仅对无地址信息的文件（如 bin）叠加到其起始地址上；hex/srecord 自带地址，传 0 即可。
    bool loadFile(const QString& filePath, QString* error = nullptr, quint64 baseOffset = 0);
    // 手动添加一段（起始地址 + 连续数据）
    void addSegment(const AxfMemorySegment& seg);
    void addSegment(quint64 start, const QByteArray& data);
    void clear();

    const QVector<AxfMemorySegment>& segments() const { return m_segments; }
    bool isEmpty() const { return m_segments.isEmpty(); }

    // 跨段读取 [address, address+size)（要求整个区间落在同一段内）。
    // 若指定区间在任何段中都找不到，返回 false。
    bool read(quint64 address, quint64 size, QByteArray& out) const;
    // 地址处是否至少有 size 个字节可读（且在同一段内）
    bool contains(quint64 address, quint64 size = 1) const;

private:
    const AxfMemorySegment* findSegment(quint64 address, quint64 size) const;

    QVector<AxfMemorySegment> m_segments;
};

// 一个勾选节点解析后的结果
struct AXFMEMORY_API AxfResolvedValue
{
    enum class Status {
        Ok,             // 解析成功
        NoMemory,       // 未加载内存镜像 / 地址不在镜像内
        UnknownType,    // 类型无法识别，仅给出原始字节
        InvalidNode     // 节点无有效地址或大小
    };

    QString   name;         // 完整路径名（含父链）
    QString   typeName;     // 类型名（去掉 static 前缀等）
    quint64   address = 0;
    quint64   size = 0;
    QByteArray rawBytes;    // 原始字节（小端顺序，与镜像一致）
    double   value;        // 解析成有意义的值（十进制/十六进制/浮点/字符）
    Status    status = Status::InvalidNode;
    QString   message;      // 失败或附加说明
};

#endif // PLOT_AXFMEMORY_H
