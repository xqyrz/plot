//
// IOBusManager —— app 进程侧数据管理类（单例）
//
// 职责：
//   1. 维护 IOInterface 实例集合：add()/remove()（由实例创建/销毁处登记）
//   2. 生成 IOInterface 属性快照（含 m_status），响应总线的"主动获取"
//   3. 监听实例 statusChanged 信号，通过总线 PUB 发布变更事件
//   4. 持有 BusServer，启动时绑定 inproc 地址
//
// 说明：并存保留原有 MDB + fun(IOOBJS) 机制，本类是其上的消息总线通道。
//
#ifndef MV_IOBUSMANAGER_H
#define MV_IOBUSMANAGER_H

#include <QObject>
#include <QMutex>
#include <QSet>
#include <QTimer>
#include <QJsonObject>
#include <string>
#include <functional>

#include "../plug/io/iointerface.h"
#include "iomsg.h"
#include "msgbus.h"

class IOBusManager : public QObject {
    Q_OBJECT
public:
    static IOBusManager* instance();
    using ReplayHandler = std::function<QJsonObject(const std::string& topic, const QJsonObject& payload)>;
    // 启动总线服务端（app 启动时调用一次）
    bool start();
    void stop();
    void push_InterfaceListUpdate( QList<InterfaceBase*> result);
    void setReplay(const std::string& filter, ReplayHandler handler);
     msgbus::BusClient* hanle()
    {
        return &m_client;
    }
private:
    explicit IOBusManager(QObject* parent = nullptr);
    ~IOBusManager() override;
    void publishListChanged();

private:
    // 进程内 topic 路由器 + 本节点总线客户端（app 既是 router 也是普通节点）
    msgbus::BusBroker m_broker;
    msgbus::BusClient m_client;
    mutable QMutex m_mutex;
    bool m_started = false;
};

#endif // MV_IOBUSMANAGER_H
