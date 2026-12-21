#include "ajlinkarm.h"
#include "jlinkarm.h"
#include <QTimerEvent>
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

    run();
    m_client.subscribe(readConfigTopic(reinterpret_cast<qlonglong>(this)).toStdString(),[this](
        const std::string& topic, const QJsonObject& payload)
    {
        qDebug()<<payload;
        auto m = payload["readMemory"].toArray();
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
    close();
    delete _handle;
}

void AJLinkArm::run()
{
    // 用 QObject 内建定时器替代 QTimer 成员；避免重复启动
    if (timerId < 0) {
        timerId = startTimer(m_interval);
    }
}

void AJLinkArm::timerEvent(QTimerEvent* event)
{
    if (event && event->timerId() == timerId) {
        do_read();
        return;
    }
    IOInterface::timerEvent(event);
}

bool AJLinkArm::open()
{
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

    setStatus(PLUG::OPEN_STATUS);
    return false;
}

bool AJLinkArm::close()
{
    setStatus(PLUG::CLOSE_STATUS);
    // 先停止周期读取定时器
   // if (timerId >= 0) {
   //     killTimer(timerId);
   //     timerId = -1;
   // }
    // 再关闭 JLink 设备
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
    if (!_handle || !_handle->jlinkIsOpen()) {
        return;
    }
    for (AxfMemorySegment& seg : readMemory) {
        if (seg.size() == 0) {
            continue;
        }
        // 周期读取：把设备内存直接读进段自身的数据缓冲，原地更新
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
    if (readMemory.size())
    {
        emit signals_OUT_Memory(readMemory);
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
