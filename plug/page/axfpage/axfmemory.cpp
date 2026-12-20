//
// 内存段实现。hex/srecord/bin 的解析复用 lib/hex 的 BinFile。
//

#include "axfmemory.h"
#include <binfile.h>

#include <QMap>
#include <algorithm>

AxfMemorySegment::AxfMemorySegment(quint64 start, QByteArray data)
    : m_start(start)
    , m_data(std::move(data))
{
}

bool AxfMemorySegment::contains(quint64 address) const
{
    return !m_data.isEmpty()
        && address >= m_start
        && address < end();
}

bool AxfMemorySegment::read(quint64 address, quint64 size, QByteArray& out) const
{
    if (size == 0) {
        out.clear();
        return true;
    }
    if (!contains(address) || size > static_cast<quint64>(m_data.size())
        || address - m_start > static_cast<quint64>(m_data.size()) - size) {
        return false;
    }
    out = m_data.mid(static_cast<int>(address - m_start), static_cast<int>(size));
    return true;
}

uchar AxfMemorySegment::byteAt(quint64 address, bool* ok) const
{
    if (ok) *ok = false;
    if (!contains(address)) {
        return 0;
    }
    if (ok) *ok = true;
    return static_cast<uchar>(m_data.at(static_cast<int>(address - m_start)));
}

bool AxfMemoryImage::loadFile(const QString& filePath, QString* error, quint64 baseOffset)
{
    auto fail = [&](const QString& msg) -> bool {
        if (error) *error = msg;
        return false;
    };

    if (filePath.isEmpty()) {
        return fail(QStringLiteral("文件路径为空"));
    }

    try {
        BinFile bin(filePath.toStdString());
        if (!bin.load(filePath.toStdString())) {
            return fail(QStringLiteral("加载文件失败: %1").arg(filePath));
        }

        // BinFile 用 map<地址,字节> 存储；data_splite() 按连续性切成多段。
        // 这里不依赖切分结果，直接遍历有序 map 自行聚合成连续段，行为更可控。
        const std::map<uint64_t, uint64_t>& addrBytes = bin.data();
        m_segments.clear();
        if (addrBytes.empty()) {
            return fail(QStringLiteral("文件未解析出任何数据: %1").arg(filePath));
        }

        quint64 curStart = 0;
        quint64 curEnd = 0;      // 开区间
        QByteArray cur;
        bool hasCur = false;

        auto flush = [&]() {
            if (hasCur && !cur.isEmpty()) {
                m_segments.append(AxfMemorySegment(curStart, cur));
            }
            cur.clear();
            hasCur = false;
        };

        for (const auto& kv : addrBytes) {
            const quint64 addr = kv.first + baseOffset;
            const uchar byte = static_cast<uchar>(kv.second & 0xFF);
            if (!hasCur || addr != curEnd) {
                flush();
                curStart = addr;
                curEnd = addr;
                hasCur = true;
            }
            cur.append(static_cast<char>(byte));
            curEnd = addr + 1;
        }
        flush();

        std::sort(m_segments.begin(), m_segments.end(),
                  [](const AxfMemorySegment& a, const AxfMemorySegment& b) {
                      return a.start() < b.start();
                  });
        return true;
    } catch (const std::exception& e) {
        return fail(QStringLiteral("解析异常: %1").arg(QString::fromUtf8(e.what())));
    } catch (...) {
        return fail(QStringLiteral("解析文件发生未知异常: %1").arg(filePath));
    }
}

void AxfMemoryImage::addSegment(const AxfMemorySegment& seg)
{
    if (!seg.isEmpty()) {
        m_segments.append(seg);
    }
}

void AxfMemoryImage::addSegment(quint64 start, const QByteArray& data)
{
    addSegment(AxfMemorySegment(start, data));
}

void AxfMemoryImage::clear()
{
    m_segments.clear();
}

const AxfMemorySegment* AxfMemoryImage::findSegment(quint64 address, quint64 size) const
{
    if (size == 0) {
        return nullptr;
    }
    for (const AxfMemorySegment& seg : m_segments) {
        if (seg.contains(address)
            && size <= static_cast<quint64>(seg.data().size())
            && address - seg.start() <= static_cast<quint64>(seg.data().size()) - size) {
            return &seg;
        }
    }
    return nullptr;
}

bool AxfMemoryImage::read(quint64 address, quint64 size, QByteArray& out) const
{
    if (size == 0) {
        out.clear();
        return true;
    }
    const AxfMemorySegment* seg = findSegment(address, size);
    if (!seg) {
        return false;
    }
    return seg->read(address, size, out);
}

bool AxfMemoryImage::contains(quint64 address, quint64 size) const
{
    return findSegment(address, size) != nullptr;
}
