#include "ajlinkarm.h"
#include "jlinkarm.h"
#include <QDebug>
#include <QThread>
#include <utility>

namespace {
// 深拷贝各段数据：保证读取线程持有的快照与配置缓冲、以及不同批次之间互不共享数据
QVector<AxfMemorySegment> copySegments(const QVector<AxfMemorySegment>& src)
{
    QVector<AxfMemorySegment> out;
    out.reserve(src.size());
    auto time =QDateTime::currentDateTime();
    for (const AxfMemorySegment& seg : src) {
        const QByteArray& data = seg.data();
        out.append(AxfMemorySegment(seg.start(), QByteArray(data.constData(), data.size())));
        out.last().setDateTime(time);
    }
    return out;
}
}

AJLinkArm::AJLinkArm(PLUG::Config config, QObject* parent)
    :IOInterface("aJlinkArm", config)
    ,_handle(new JlinkARM())
{
    m_outputPorts<<PLUG::OutputType::OUT_Memory;
    qDebug()<<"version:"<<_handle->jlinkGetDLLVersionFunc();
    addCallback(0,[this](const PLUG::Frame& frame)
        {
            emit rx_frame(frame);
        });

    // 读取线程只负责入队并通知；主线程收到 QueuedConnection 后消费队列发出信号
    connect(this, &AJLinkArm::memoryReady,
            this, &AJLinkArm::flushMemoryQueue, Qt::QueuedConnection);

    run();
    m_client.subscribe(readConfigTopic(reinterpret_cast<qlonglong>(this)).toStdString(),[this](
        const std::string& topic, const QJsonObject& payload)
    {
        if (m_stopRequested.load(std::memory_order_acquire)) {
            return;
        }
        qDebug()<<payload;
        auto m = payload["readMemory"].toArray();
        QMutexLocker lock(&m_readMemoryMutex);
        readMemory.clear();
        for (auto const& var:m)
        {
            auto obj = var.toObject();
            auto addr = obj["addr"].toInt();
            auto size = obj["size"].toInt();
            //qDebug()<<addr<<size;
            readMemory.append(AxfMemorySegment(addr,size));
        }
    });
}

AJLinkArm::~AJLinkArm()
{
    stopReadThread();
    close();
    delete _handle;
}

void AJLinkArm::run()
{
    startReadThread();
}

void AJLinkArm::startReadThread()
{
    if (m_readThread) {
        return;   // 读取线程长期运行，重复调用 run() 不重复启动
    }
    m_stopRequested.store(false, std::memory_order_release);
    m_readThread = QThread::create([this]() { readThreadLoop(); });
    m_readThread->start();
}

void AJLinkArm::stopReadThread()
{
    if (!m_readThread) {
        return;
    }
    m_stopRequested.store(true, std::memory_order_release);
    {
        QMutexLocker lock(&m_waitMutex);
        m_waitCondition.wakeAll();
    }
    if (m_readThread->isRunning() && m_readThread != QThread::currentThread()) {
        m_readThread->quit();
        m_readThread->wait();
    }
    delete m_readThread;
    m_readThread = nullptr;
}

void AJLinkArm::readThreadLoop()
{
    while (!m_stopRequested.load(std::memory_order_acquire)) {
        do_read();
        QMutexLocker lock(&m_waitMutex);
        if (m_stopRequested.load(std::memory_order_acquire)) {
            break;
        }
        m_waitCondition.wait(&m_waitMutex, static_cast<unsigned long>(m_interval));
    }
}

void AJLinkArm::flushMemoryQueue()
{
    // 主线程消费：按 FIFO 顺序逐批发出，每批数据独立持有，不会被后续读取覆盖
    while (true) {
        QVector<AxfMemorySegment> batch;
        {
            QMutexLocker lock(&m_queueMutex);
            if (m_memoryQueue.isEmpty()) {
                return;
            }
            batch = std::move(m_memoryQueue.dequeue());
        }
        if (!batch.isEmpty()) {
            emit signals_OUT_Memory(batch);
        }
    }
}

bool AJLinkArm::open()
{
    // 与读取线程互斥访问 _handle；锁在 setStatus 之前释放，避免状态回调重入死锁
    {
        QMutexLocker lock(&m_handleMutex);
        if (_handle->jlinkIsOpen())
        {
            _handle->jlinkClose();
        }
       qDebug()<< _handle->jlinkOpen();

        if(_handle->jlinkExecCommandFunc(QString("device=STM32G431CB").toUtf8().data(),0,0)){
           qWarning()<< QString("<font color='red'>设置mcu为 %1 失败，检查连接</font>").arg("STM32G431CB");
            return false;
        }
        else{
           // emit info((QString("device=%1").arg(CPU).toUtf8().data()));
        }

        if(_handle->jlinkTIFSelectFunc(JlinkARM::JLINKARM_TIF_SWD))
        {
        //    emit errInfo(swd_not);
            qWarning()<< QString("<font color='red'>设置SWD模式失败</font>");
            _handle->jlinkClose();
            return false;
        }
        else{
          //  emit info(QString("SWD模式"));
        }
        _handle->jlinkSetSpeedFunc(4000);

        if(_handle->jlinkConnectFunc()){
           qWarning()<< QString("<font color='red'>设置mcu速率为 %1kb 失败，检查连接</font>")
            .arg(4000);
            _handle->jlinkClose();
            return false;
        }
        else{
          //  emit info("speed  "+QString::number(this->speed?1000:4000)+"kb");
        }
        if(!_handle->jlinkIsConnectedFunc()){
          //  emit errInfo(cpu_connectFaild);
            qWarning()<< QString("<font color='red'>连接失败</font>");
            _handle->jlinkClose();
        }
        else{
           // emit info("connect success");
        }
        qDebug()<<"SN : "<< _handle->jlinkGetSNFunc();
        qDebug()<<"HV : "<< _handle->jlinkGetHardwareVersionFunc();
        qDebug()<<"ID : "<< _handle->jlinkGetIdFunc();
        qDebug()<<"CID: "<< _handle->jlinkGetCoreIdFunc();
        qDebug()<<"SPE: "<< _handle->jlinkGetSpeedFunc();
        config.dev = QString("SH:%1").arg(_handle->jlinkGetSNFunc(),8,16);
        char buf[1024];
        _handle->jlinkGetFirmwareStringFunc(buf,sizeof(buf));
        _handle->jlinkExecCommandFunc("ShowEmuInfo", 0, 0);
        qDebug()<<"Firmware: "<<buf;
    }

    setStatus(PLUG::OPEN_STATUS);
    return false;
}

bool AJLinkArm::close()
{
    setStatus(PLUG::CLOSE_STATUS);
    // 等待读取线程完成当前周期后再关闭 JLink 设备
    QMutexLocker lock(&m_handleMutex);
    if (_handle && _handle->jlinkIsOpen()) {
        _handle->jlinkClose();
    }
    return true;
}

int AJLinkArm::write(const PLUG::Frame&)
{
    return 0;
}

int AJLinkArm::write(const QList<PLUG::Frame>&)
{
    return 0;
}

void AJLinkArm::do_read()
{
    // 在读取线程中执行：持有 handle 锁期间设备不会被 open/close
    QMutexLocker handleLock(&m_handleMutex);
    if (!_handle || !_handle->jlinkIsOpen()) {
        return;
    }
    // 深拷贝配置段为独立快照，避免与配置回调线程并发访问 readMemory 及段缓冲
    QVector<AxfMemorySegment> snapshot;
    {
        QMutexLocker memoryLock(&m_readMemoryMutex);
        snapshot = copySegments(readMemory);
    }
    for (AxfMemorySegment& seg : snapshot) {
        if (seg.size() == 0) {
            continue;
        }
        // 周期读取：把设备内存直接读进快照段自身的数据缓冲，原地更新
        QByteArray& buf = seg.mutableData();
        int ret = _read(
            static_cast<unsigned int>(seg.start()),
            static_cast<int>(buf.size()),
            buf.data());
       // qDebug()<<seg.start()<<seg.data();
        if (ret != 0) {
            qWarning() << "AJLinkArm read memory failed at 0x"
                       << QString::number(seg.start(), 16)
                       << "size" << buf.size() << "err" << ret;
        }
    }
    if (snapshot.size())
    {
        // 生产一批独立快照入队，再由主线程消费并发出 signals_OUT_Memory；
        // 读取线程不等待主线程刷新，且不会覆盖已入队数据
        {
            QMutexLocker queueLock(&m_queueMutex);

            m_memoryQueue.enqueue(std::move(snapshot));
        }
        emit memoryReady();
        //m_client.publish()
    }
}

int AJLinkArm::_read(unsigned int addr, int len, char* buf)
{
    static QList<PLUG::Frame> frames{
        PLUG::Frame{
        .RT =   PLUG::RT::RX
            }
    };

    if (auto ret =  _handle->jlinkReadMemFunc(addr,len,buf))
    {
        return ret;
    }
    else
    {
      frames[0].info   =  this->config;
      frames[0].info.ch = QString("0x%1").arg(addr,8,16,QChar('0'));
      frames[0].time   =   QDateTime::currentDateTime();
      frames[0].data = QByteArray((char*)buf, len);
        _readReady(frames);
      return ret;
    }
}
