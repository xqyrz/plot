#pragma once

#include <array>
#include <atomic>
#include <QMutex>
#include <QQueue>
#include <QWaitCondition>
#include "../../../common/plug/io/iointerface.h"
#include "jlinkarm.h"
#include "axfmemory.h"
class JlinkARM;
class QThread;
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
   // 读取线程产出一批内存快照并入队后，通知主线程消费并发出 signals_OUT_Memory
   void memoryReady();
public   slots:
    void tx_frame(const PLUG::Frame& frame){write(frame);};
private slots:
    void flushMemoryQueue();
private:
    void startReadThread();
    void stopReadThread();
    void readThreadLoop();
    void do_read();
    int _read(unsigned int addr, int len, char* buf) ;
private:
    std::array<char, 1024> recv_buffer_;
    QVector<AxfMemorySegment> readMemory;
    QMutex m_readMemoryMutex;                 // 保护 readMemory（配置回调线程 <-> 读取线程）
    QMutex m_handleMutex;                     // 保护 _handle 的打开/关闭/读取互斥
    JlinkARM* _handle;
    QThread* m_readThread = nullptr;          // 长期运行的读取线程
    std::atomic<bool> m_stopRequested{false};
    QMutex m_waitMutex;
    QWaitCondition m_waitCondition;           // 可中断的周期等待，便于快速停止线程
    QQueue<QVector<AxfMemorySegment>> m_memoryQueue;
    QMutex m_queueMutex;                      // 保护 m_memoryQueue（读取线程生产 <-> 主线程消费）
    int  m_interval = 2;   // 周期读取间隔（毫秒）
};
