#pragma once

#include <array>
#include "../../../common/plug/io/iointerface.h"
#include "jlinkarm.h"
#include "axfmemory.h"
class JlinkARM;
class QTimerEvent;
class AJLinkArm : public IOInterface
{
    Q_OBJECT
        Q_PLUGIN_METADATA(IID IOInterface_Id FILE "ajlinkarm.json")
        Q_INTERFACES(IOInterface)
public:
    explicit AJLinkArm(PLUG::Config config = PLUG::Config(), QObject* parent = nullptr);
    static QString readConfigTopic(qlonglong ptr){return headBase()+QString("AJLinkArm/readConfig/%1").arg(ptr);}
    ~AJLinkArm() override;
    void run() override;
    bool open() override;
    bool close() override;
    int write(const PLUG::Frame&) override;
    int write(const QList<PLUG::Frame>&) override;
signals:
   void rx_frame(const PLUG::Frame&);
public   slots:
    void tx_frame(const PLUG::Frame& frame){write(frame);};
protected:
    // QObject 定时器回调：周期性读取 readMemory 中各内存段并更新其值
    void timerEvent(QTimerEvent* event) override;
private:
    void do_read();
    int _read(unsigned int addr, int len, char* buf) ;
private:
    std::array<char, 1024> recv_buffer_;
    QVector<AxfMemorySegment> readMemory;
    JlinkARM* _handle;
    int  timerId = -1;      // startTimer 返回的定时器 ID，-1 表示未启动
    int  m_interval = 1;   // 周期读取间隔（毫秒）
};
