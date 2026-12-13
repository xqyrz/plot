//
// Created by 25137 on 26-3-13.
//

#ifndef IOWPAGE_H
#define IOWPAGE_H

#include <QJsonObject>
#include <QWidget>
#include <functional>
#include <QQueue>
#include <atomic>
#include "page/pagebase.h"
#include "../../../common/bus/msgbus.h"
QT_BEGIN_NAMESPACE
namespace Ui { class IOWPage; }
QT_END_NAMESPACE
class IOInterface;
class IOWPage : public PageBase {
Q_OBJECT
    Q_INTERFACES(PageBase)
    Q_PLUGIN_METADATA(IID PageBase_Id FILE "iowpage.json")
public:
    explicit IOWPage(QWidget *parent = nullptr);
    ~IOWPage() override;
private:
      void timerEvent(QTimerEvent *event) override;
private slots:
    void on_devOpen_clicked();
    void on_busPoll_timeout();            // 定时用 request 请求 IOInterface 快照
    void on_busReply(const QJsonObject& reply);  // request 应答（GUI 线程），刷新快照
private:
    void applySnapshot(const bus::IOQueryResult& result);  // 将快照刷新到 UI
public slots:
   void slots_IN_IO_RX(const PLUG::Frame&) override;
    void setIOobjs(const QList<IOInterface*>&);
public:

private:
    Ui::IOWPage *m_ui;
    std::function<void(QJsonObject&)> fun;
    QList<IOInterface*> ioObjs;
    QQueue<PLUG::Frame> m_rFrames;
    int m_rTimer{0};

    // 消息总线客户端（REQ 主动获取 + SUB 订阅变更）
    msgbus::BusClient m_busClient;
    int m_busPollTimer{0};              // 定时拉取（GUI 线程）
    std::atomic<bool> m_busDirty{false};  // SUB 线程置位：请求立即刷新
};


#endif //IOWPAGE_H
