//
// Created by 25137 on 26-1-10.
//

#ifndef INTERFACEBASE_H
#define INTERFACEBASE_H
#include <QDebug>
#include "interfacecommon.h"

#include "bus/msgbus.h"
class AxfMemorySegment;
// InterfaceBase 等公共接口类统一由 plugcommon 共享库导出，
// 全工程（app + 各插件）只保留一份 staticMetaObject 与 vtable。
// plugcommon 自身编译时定义 PLUGCOMMON_LIBRARY，其余目标自动为 dllimport。
#include "plugcommon_export.h"
static QDateTime zeroTime(QDateTime* time = nullptr)
{
    static QDateTime t=QDateTime::currentDateTime();
    if (time) t = *time;
    return t;
}
class PLUGCOMMON_EXPORT InterfaceBase : public QObject {
    Q_OBJECT
public:
    typedef enum
    {
        IOOBJS
    }KEYS;
    InterfaceBase(QString head="interface/defalut",int _id=0, QObject* parent=nullptr);
    virtual ~InterfaceBase()
    {
    }
    inline PLUG::_SIGNALS getSignalData()
    {
        PLUG::_SIGNALS signal;
        // signal.time = QDateTime::currentDateTime().toMSecsSinceEpoch();
        signal.ID.res = 1;
        signal.ID.type = id;

        return signal;
    }

    static QString listTopic(){return headBase() +QString("list");};
    const char* getSignal(PLUG::OutputType index) const;
    const char* getSlot(PLUG::InputType index) const;
    const char* getSignal(int index) const
    {
        if ( m_outputPorts.size()> index)
        return getSignal(m_outputPorts.at(index));
        else return nullptr;;
    };
    const char* getSlot(int index) const
    {
        if ( m_inputPorts.size()> index)
        return getSlot(m_inputPorts.at(index));
        else return nullptr;;
    };
    QList<PLUG::InputType> inputPorts()const{return m_inputPorts;}
    QList<PLUG::OutputType> outputPorts()const{return m_outputPorts;}
    virtual QList<std::tuple<QVariant::Type,QString,QVariant>> getConfig(){return {};};
    virtual void setConfig(const QList<std::tuple<QVariant::Type,QString,QVariant>> &){};
    void fun(const QString& key,const void * value)
    {
        if (m_funs.contains(key))
        {
            m_funs[key](value);
        }
    }
    QString getName() const { return m_name; }
    int getType() const { return m_type; }

    enum
    {
        DefaultEnum,
        IOInterfaceEnum,
        PageBaseEnum
    };
public:
    static QString headBase(){return "itf/";};
signals:
    void signals_OUT_IO_TX(const PLUG::Frame&);
    void signals_OUT_IO_RX(const PLUG::Frame&);
    void signals_OUT_APP_TX(const PLUG::Frame&);
    void signals_OUT_APP_RX(const PLUG::Frame&);
    void signals_OUT_APP_SIGNAL(const QList<PLUG::_SIGNALS>&);
    void signals_OUT_Memory(const QVector<AxfMemorySegment>&);
public slots:
    virtual void slots_IN_VIRTUAL_TX(const PLUG::Frame&);
    virtual void slots_IN_IO_TX(const PLUG::Frame&);
    virtual void slots_IN_IO_RX(const PLUG::Frame&);
    virtual void slots_IN_APP_TX(const PLUG::Frame&);
    virtual void slots_IN_APP_RX(const PLUG::Frame&);
    virtual void slots_IN_APP_SIGNAL(const QList<PLUG::_SIGNALS>&);
    virtual void slots_IN_Memory(const QVector<AxfMemorySegment>&);
protected:
    QMap<QString,  std::function<void(const void*)>> m_funs;
     int m_type = DefaultEnum;
     QString m_name = "UNKNOW";
    QList<PLUG::InputType> m_inputPorts;
    QList<PLUG::OutputType> m_outputPorts;
    msgbus::BusClient m_client;
    const QString topicHead;
    // 消息总线客户端（REQ 主动获取 + SUB 订阅变更）
    msgbus::BusClient m_busClient;
    const uint32_t id;
};
#endif //INTERFACEBASE_H
