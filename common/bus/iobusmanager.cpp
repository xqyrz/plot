//
// IOBusManager 实现
//
#include "iobusmanager.h"

#include <QDebug>
#include <QDateTime>
#include <QJsonObject>
#include <QJsonArray>
IOBusManager* IOBusManager::instance()
{
    static IOBusManager obj;
    return &obj;
}

IOBusManager::IOBusManager(QObject* parent)
    : QObject(parent)
{
}

IOBusManager::~IOBusManager()
{
    stop();
}

bool IOBusManager::start()
{
    if (m_started) return true;

    // 1. 启动进程内 topic 路由器（broker）
    if (!m_broker.start()) {
        qWarning() << "[IOBusManager] BusBroker start failed";
        return false;
    }
    // 2. 本节点接入总线
    if (!m_client.start()) {
        qWarning() << "[IOBusManager] BusClient start failed";
        m_broker.stop();
        return false;
    }

    m_started = true;
    qInfo() << "[IOBusManager] started, broker in=" << msgbus::kAddrIn
            << " out=" << msgbus::kAddrOut;
    //debug
    m_client.subscribe((InterfaceBase::headBase()+"#").toStdString(),[](const std::string& topic, const QJsonObject& payload)
    {
        qDebug()<<"bus:"<<QString::fromStdString(topic)<<payload;
    });
    return true;
}

void IOBusManager::stop()
{
    if (!m_started) return;
    m_client.stop();
    m_broker.stop();
    m_started = false;
}



void IOBusManager::push_InterfaceListUpdate(QList<InterfaceBase*> result)
{
    QJsonObject meta;
    QJsonArray array;

    for (auto & var:result)
    {
        QJsonObject interface;
        interface["id"] =  (qint64)(var);
        interface["name"] =  var->getName();
       // if (var->getType() == InterfaceBase::IOInterfaceEnum)
        {
            array.append(interface);
        }
    }
    meta["plug"] = array;

    m_client.publish(InterfaceBase::listTopic().toStdString(),meta);
}
void IOBusManager::setReplay(const std::string& filter, IOBusManager::ReplayHandler replayhandler)
{
    auto reply = "reply/"+filter;
    m_client.subscribe(reply,[replayhandler,this](const std::string& topic, const QJsonObject& payload)
    {
        auto obj =replayhandler(topic,payload);
        m_client.publish(payload.value("replyID").toString().toStdString(),obj);
    });
}
void IOBusManager::publishListChanged()
{
    bus::IOEvent ev;
    ev.kind = bus::IOEvent::LIST_CHANGED;
    m_client.publish(InterfaceBase::listTopic().toStdString(), ev.toJson());
}
