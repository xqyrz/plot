//
// 进程内消息总线的 JSON 消息结构（nng + JSON 模式）
//
// 全部为普通 C++ 结构体 + QJson 序列化，header-only：
//   app 与插件各自包含本头文件即可；
//   无需 protoc、无需生成 .pb.cc、无需链接 libprotobuf。
//   跨 DLL 只传 UTF-8 JSON 字节，不传 C++ 对象/裸指针。
//
#ifndef MV_IOMSG_H
#define MV_IOMSG_H

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace bus {

// PLUG::STATUS: 0=OPEN, 1=CLOSE, 2=FAIL
inline QString statusText(int s)
{
    switch (s) {
        case 0: return QStringLiteral("OPEN");
        case 1: return QStringLiteral("CLOSE");
        case 2: return QStringLiteral("FAIL");
        default: return QStringLiteral("UNKNOWN");
    }
}

// 单个 IOInterface 实例的属性快照
struct IOObjInfo {
    quint64 ptr = 0;          // 对象地址（仅作稳定标识，禁止跨模块解引用）
    QString name;             // getName()
    int type = 0;             // getType()
    int status = 0;           // PLUG::STATUS: 0=OPEN, 1=CLOSE, 2=FAIL
    QString statusText;       // OPEN / CLOSE / FAIL
    QString dev;              // config.dev
    QString ch;               // config.ch
    QString ownDev;           // config.own_dev
    QString ownCh;            // config.own_ch
    int readCount = 0;
    int writeCount = 0;
    int errorCount = 0;

    QJsonObject toJson() const
    {
        QJsonObject o;
        // 指针与时间戳用字符串承载，避免 QJsonValue(double) 对 64 位整数丢精度
        o[QStringLiteral("ptr")]         = QString::number(ptr, 16);
        o[QStringLiteral("name")]        = name;
        o[QStringLiteral("type")]        = type;
        o[QStringLiteral("status")]      = status;
        o[QStringLiteral("status_text")] = statusText;
        o[QStringLiteral("dev")]         = dev;
        o[QStringLiteral("ch")]          = ch;
        o[QStringLiteral("own_dev")]     = ownDev;
        o[QStringLiteral("own_ch")]      = ownCh;
        o[QStringLiteral("read_count")]  = readCount;
        o[QStringLiteral("write_count")] = writeCount;
        o[QStringLiteral("error_count")] = errorCount;
        return o;
    }

    static IOObjInfo fromJson(const QJsonObject& o)
    {
        IOObjInfo x;
        x.ptr         = o.value(QStringLiteral("ptr")).toString().toULongLong(nullptr, 16);
        x.name        = o.value(QStringLiteral("name")).toString();
        x.type        = o.value(QStringLiteral("type")).toInt();
        x.status      = o.value(QStringLiteral("status")).toInt();
        x.statusText  = o.value(QStringLiteral("status_text")).toString();
        x.dev         = o.value(QStringLiteral("dev")).toString();
        x.ch          = o.value(QStringLiteral("ch")).toString();
        x.ownDev      = o.value(QStringLiteral("own_dev")).toString();
        x.ownCh       = o.value(QStringLiteral("own_ch")).toString();
        x.readCount   = o.value(QStringLiteral("read_count")).toInt();
        x.writeCount  = o.value(QStringLiteral("write_count")).toInt();
        x.errorCount  = o.value(QStringLiteral("error_count")).toInt();
        return x;
    }
};

// 主动获取请求（REQ/REP）：插件 -> app
struct IOQuery {
    int reserved = 0;   // 预留：0=拉取全部

    QJsonObject toJson() const
    {
        QJsonObject o;
        o[QStringLiteral("reserved")] = reserved;
        return o;
    }
    static IOQuery fromJson(const QJsonObject& o)
    {
        IOQuery q;
        q.reserved = o.value(QStringLiteral("reserved")).toInt();
        return q;
    }
};

// 主动获取响应：app -> 插件
struct IOQueryResult {
    QVector<IOObjInfo> objects;
    qint64 timestamp = 0;

    QJsonObject toJson() const
    {
        QJsonArray arr;
        for (const IOObjInfo& x : objects) arr.append(x.toJson());
        QJsonObject o;
        o[QStringLiteral("objects")]   = arr;
        o[QStringLiteral("timestamp")] = QString::number(timestamp);
        return o;
    }
    static IOQueryResult fromJson(const QJsonObject& o)
    {
        IOQueryResult r;
        r.timestamp = o.value(QStringLiteral("timestamp")).toString().toLongLong();
        const QJsonArray arr = o.value(QStringLiteral("objects")).toArray();
        for (const QJsonValue& v : arr) r.objects.append(IOObjInfo::fromJson(v.toObject()));
        return r;
    }
};

// 订阅发布事件（PUB/SUB）：app -> 插件
struct IOEvent {
    enum Kind {
        STATUS_CHANGED = 0,  // 某实例状态变化
        LIST_CHANGED   = 1   // 实例数量/列表变化
    };
    Kind kind = STATUS_CHANGED;
    quint64 ptr = 0;
    QString name;
    QJsonObject value;
    QJsonObject toJson() const
    {
        QJsonObject o;
        o[QStringLiteral("kind")]        = static_cast<int>(kind);
        o[QStringLiteral("ptr")]         = QString::number(ptr, 16);
        o[QStringLiteral("name")]        = name;
        o[QStringLiteral("value")] = value;
        return o;
    }
    static IOEvent fromJson(const QJsonObject& o)
    {
        IOEvent e;
        e.kind       = static_cast<Kind>(o.value(QStringLiteral("kind")).toInt(0));
        e.ptr        = o.value(QStringLiteral("ptr")).toString().toULongLong(nullptr, 16);
        e.name       = o.value(QStringLiteral("name")).toString();
        e.value      = o.value(QStringLiteral("value")).toObject();
        return e;
    }
};

} // namespace bus
#endif // MV_IOMSG_H
