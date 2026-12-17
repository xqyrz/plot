//
// Created by 25137 on 26-2-7.
//
#if _MSC_VER >= 1900
#pragma execution_character_set("utf-8")
#endif
#include "aport.h"
#include <QDebug>
#include <QThread>
#include <chrono>
#include <QJsonDocument>
#include <QJsonObject>
#include <iostream>
#include <QtSerialPort/QSerialPortInfo>
#include <utility>
using namespace  asio;
APort::APort(QObject* parent, PLUG::Config config)
    :
    IOInterface("aport",std::move(config)),
    io_context(),
    handle(new serial_port(io_context))
{

    this->config.dev = "COM4";
    this->config.ch = R"({
        "baud":1152000,
        "data":8,
        "stop":"1",
        "parity":"NONE",
        "flow":"NONE"
    })";
    addCallback(0,[this](const PLUG::Frame& frame)
    {

        emit signals_OUT_IO_RX(frame);
    });

}
APort::~APort()
{
    close();
}

// Windows 平台下获取串口
std::vector<std::string> list_available_ports_windows() {
    std::vector<std::string> comPorts;
    HKEY hKey;
    LONG result;

    // 打开设备管理器中的COM端口注册表项
    result = RegOpenKeyEx(HKEY_LOCAL_MACHINE,
        "HARDWARE\\DEVICEMAP\\SERIALCOMM",
        0, KEY_READ, &hKey);

    if (result == ERROR_SUCCESS) {
        char valueName[256];
        char portName[256];
        DWORD valueNameSize, portNameSize, type;
        DWORD index = 0;

        while (true) {
            valueNameSize = sizeof(valueName);
            portNameSize = sizeof(portName);

            result = RegEnumValue(hKey, index, valueName,
                &valueNameSize, NULL, &type,
                (LPBYTE)portName, &portNameSize);

            if (result == ERROR_NO_MORE_ITEMS) {
                break;
            }

            if (result == ERROR_SUCCESS && type == REG_SZ) {
                comPorts.push_back(portName);
            }

            index++;
        }

        RegCloseKey(hKey);
    }

    return comPorts;
}

// Linux 平台下获取串口
std::vector<std::string> list_available_ports_linux() {
    std::vector<std::string> ports;
#ifdef _WIN32
#else

    // 打开 /dev 目录
    DIR* dir = opendir("/dev");
    if (dir == nullptr) {
        std::cerr << "Failed to open /dev directory!" << std::endl;
        return ports;
    }

    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        std::string filename(entry->d_name);

        // 串口设备通常以 tty 或 ttyUSB 开头
        if (filename.find("tty") == 0 || filename.find("ttyUSB") == 0) {
            std::string port_name = "/dev/" + filename;
            ports.push_back(port_name);
        }
    }

    closedir(dir);
#endif
    return ports;
}

// 跨平台扫描串口
QStringList list_available_ports() {
    QStringList ports;

#ifdef _WIN32
    // Windows 平台扫描串口
   auto com = list_available_ports_windows();
#else
    // Linux/Unix 平台扫描串口
    auto com = list_available_ports_linux();
#endif
    for (auto&var:com)
    {
        ports.append(QString::fromStdString(var));
    }
    return ports;
}

void APort::run()
{
    // 正常情况下 close() 已经 join，这里不可 join；
    // 防御性判断，避免对 joinable 线程再次赋值导致 std::terminate
    if (_io_thread.joinable()) {
        return;
    }
    // 上一次 run() 因 stop() 退出后 io_context 处于 stopped 状态，
    // 必须 restart() 才能再次 run()，否则异步读永远不会被执行
    io_context.restart();
    _io_thread = std::thread([this]() {
        try {
            io_context.run();  // 阻塞直到所有工作完成或 stop() 被调用
        } catch (const std::exception& e) {
            qWarning() << "Exception in io_context thread:" << e.what();
        } catch (...) {
            qWarning() << "Unknown exception in io_context thread";
        }
        qInfo() << "io_context thread end";
    });
}
bool APort::open()
{
    // 先清理上一次打开的句柄、IO 线程与 io_context 状态，保证可重复 open
    close();

    try {
        const QString dev = config.dev;
        handle->open(dev.toStdString());

        QJsonObject obj = QJsonDocument::fromJson(config.ch.toUtf8()).object();
        if (obj.isEmpty()) {
            throw std::runtime_error("invalid serial config json: " + config.ch.toStdString());
        }

        // 注意：stop/parity/flow 在配置 JSON 中是字符串（见 getConfig/setConfig），
        // 不能用 toInt() 解析，否则 "1.5"/"ODD" 等会被静默当成 0，导致配置不生效
        const int baud = obj.value("baud").toInt(9600);
        const int data = obj.value("data").toInt(8);
        const QString stopStr   = obj.value("stop").toString("1");
        const QString parityStr = obj.value("parity").toString("NONE");
        const QString flowStr   = obj.value("flow").toString("NONE");

        handle->set_option(serial_port::baud_rate(baud > 0 ? baud : 9600));
        handle->set_option(serial_port::character_size(data > 0 ? data : 8));

        // 停止位："1" / "1.5" / "2"
        if (stopStr == QLatin1String("1")) {
            handle->set_option(serial_port::stop_bits(serial_port::stop_bits::one));
        } else if (stopStr == QLatin1String("1.5")) {
            handle->set_option(serial_port::stop_bits(serial_port::stop_bits::onepointfive));
        } else if (stopStr == QLatin1String("2")) {
            handle->set_option(serial_port::stop_bits(serial_port::stop_bits::two));
        } else {
            throw std::runtime_error("unsupported stop bits: " + stopStr.toStdString());
        }

        // 校验位：asio 仅暴露 NONE/ODD/EVEN（MARK/SPACE 未提供枚举）
        serial_port::parity::type parity = serial_port::parity::none;
        if (parityStr.compare(QLatin1String("NONE"), Qt::CaseInsensitive) == 0) {
            parity = serial_port::parity::none;
        } else if (parityStr.compare(QLatin1String("ODD"), Qt::CaseInsensitive) == 0) {
            parity = serial_port::parity::odd;
        } else if (parityStr.compare(QLatin1String("EVEN"), Qt::CaseInsensitive) == 0) {
            parity = serial_port::parity::even;
        } else {
            throw std::runtime_error("unsupported parity (asio only supports NONE/ODD/EVEN): "
                                     + parityStr.toStdString());
        }
        handle->set_option(serial_port::parity(parity));

        // 流控：NONE / SOFTWARE / HARDWARE
        serial_port::flow_control::type flow = serial_port::flow_control::none;
        if (flowStr.compare(QLatin1String("NONE"), Qt::CaseInsensitive) == 0) {
            flow = serial_port::flow_control::none;
        } else if (flowStr.compare(QLatin1String("SOFTWARE"), Qt::CaseInsensitive) == 0) {
            flow = serial_port::flow_control::software;
        } else if (flowStr.compare(QLatin1String("HARDWARE"), Qt::CaseInsensitive) == 0) {
            flow = serial_port::flow_control::hardware;
        } else {
            throw std::runtime_error("unsupported flow control: " + flowStr.toStdString());
        }
        handle->set_option(serial_port::flow_control(flow));

        qInfo() << "open" << dev << "baud" << baud << "data" << data
                << "stop" << stopStr << "parity" << parityStr << "flow" << flowStr;

        do_read();
        run();
        setStatus(PLUG::OPEN_STATUS);
        return true;
    }
    catch (const std::exception& e) {
        qWarning() << config.dev << "open port fail: " << QString::fromLocal8Bit(e.what());
        std::cout << e.what() << std::endl;
        // 失败后确保句柄关闭、IO 线程回收，避免残留状态影响下次 open
        close();
        return false;
    }
}
bool APort::close()
{
    // 1. 先通知上层状态
    setStatus(PLUG::CLOSE_STATUS);

    // 2. 取消挂起的异步操作并关闭句柄（close 会让 async_read 以 operation_aborted 完成）
    try {
        if (handle && handle->is_open()) {
            handle->cancel();
            handle->close();
        }
    } catch (const std::exception& e) {
        qWarning() << config.dev << "close port error: " << e.what();
    }

    // 3. 停止 io_context 并回收 IO 线程。
    //    不 join 会导致：析构时 joinable 线程被销毁 -> std::terminate；
    //    再次 open() 时 run() 对 joinable 线程赋值 -> std::terminate。
    io_context.stop();
    if (_io_thread.joinable()) {
        _io_thread.join();
    }
    return true;
}
int APort::write(const PLUG::Frame& frame)
{
    if (!handle->is_open()) {return 0;}
    return handle->write_some(asio::buffer(frame.data.data(), frame.data.size()));
}
int APort::write(const QList<PLUG::Frame>& frames)
{
    foreach (const PLUG::Frame& frame, frames)
    {
        write(frame);
    }
    return 0;
}
QList<std::tuple<QVariant::Type, QString, QVariant>> APort::getConfig()
{
    QList<std::tuple<QVariant::Type, QString, QVariant>> temp;
    // auto ports = QSerialPortInfo::availablePorts();
    auto ports = list_available_ports();
    auto obj = QJsonDocument::fromJson(config.ch.toUtf8()).object();
    if (ports.contains(config.dev))
    {
        ports.removeOne(config.dev);
        ports.insert(0,config.dev);
    }
    temp.append(std::make_tuple(QVariant::StringList, "COM", ports));
    temp.append(std::make_tuple(QVariant::Int, "波特率", obj["baud"].toInt()));
    temp.append(std::make_tuple(QVariant::Int, "数据位", obj["data"].toInt()));
    auto _stop = stop;
    if (_stop.contains(obj["stop"].toString()))
    {
        auto var = obj["stop"].toString();
        _stop.removeOne(var);
        _stop.insert(0,var);
    }
    temp.append(std::make_tuple(QVariant::StringList, "停止位", _stop));
    auto _check = check;
    if (_check.contains(obj["parity"].toString()))
    {
        auto var = obj["parity"].toString();
        _check.removeOne(var);
        _check.insert(0,var);
    }
    auto _flow = flow;
    if (_flow.contains(obj["flow"].toString()))
    {
        auto var = obj["flow"].toString();
        _flow.removeOne(var);
        _flow.insert(0,var);
    }
    temp.append(std::make_tuple(QVariant::StringList, "校验位", _check));
    temp.append(std::make_tuple(QVariant::StringList, "流控位", _flow));
    return temp;
}
void APort::setConfig(const QList<std::tuple<QVariant::Type, QString, QVariant>>& tuples)
{
    auto obj = QJsonDocument::fromJson(config.ch.toUtf8()).object();
    for (auto& t:tuples)
    {
       // qDebug()<<std::get<0>(t)<<std::get<1>(t)<<std::get<2>(t);
        if (std::get<1>(t) == "COM")
        {
            config.dev = std::get<2>(t).toString();
        }
        else  if (std::get<1>(t) == "波特率")
        {
            obj["baud"] =  std::get<2>(t).toInt();
        }
        else if (std::get<1>(t) == "数据位")
        {
            obj["data"] =  std::get<2>(t).toInt();
        }
        else if (std::get<1>(t) == "停止位")
        {
            obj["stop"] =  std::get<2>(t).toString();
        }
        else if (std::get<1>(t) == "校验位")
        {
            obj["parity"] =  std::get<2>(t).toString();
        }
        else if (std::get<1>(t) == "流控位")
        {
            obj["flow"] =  std::get<2>(t).toString();
        }
    }
    config.ch = QJsonDocument(obj).toJson();
}
void APort::do_read()
{
    // 句柄已关闭时不再投递，避免在关闭/重开竞态中发起无效异步读
    if (!handle || !handle->is_open()) {
        return;
    }
    handle->async_read_some(
    asio::buffer(recv_buffer_),
    [this](std::error_code ec, std::size_t bytes_recvd) {
        if (!ec && bytes_recvd > 0) {
            QList<PLUG::Frame> frames;
            frames.append(PLUG::Frame{
                this->config,
                QDateTime::currentDateTime(),
                PLUG::RT::RX,
                QByteArray(recv_buffer_.data(), static_cast<int>(bytes_recvd))
            });
            this->_readReady(frames);
        } else if (ec) {
            // 关闭/取消导致的中止，或句柄已关闭：停止接收循环，不再重新投递
            if (ec == asio::error::operation_aborted || !handle->is_open()) {
                return;
            }
            // 其它临时错误：记录后继续监听，避免接收永久停止
            qWarning() << "Port Receive error: "
                       << QString::fromLocal8Bit(ec.message().c_str());
        }
        // 继续监听下一个包（关闭/中止分支已 return）
        do_read();
    });
}
