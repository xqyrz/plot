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

public slots:
   void slots_IN_IO_RX(const PLUG::Frame&) override;
   void setIOobjs(const QList<IOInterface*>&);
   void upDateIOobj();
   void ioStatusChanged();
private slots:
   void on_ioobj_currentIndexChanged(int index);
public:

private:
    Ui::IOWPage *m_ui;
    QQueue<PLUG::Frame> m_rFrames;
    int m_rTimer{0};


    int m_busPollTimer{0};              // 定时拉取（GUI 线程）
    QList<IOInterface*> m_ioObjs;
    QString old_io;
    QList<msgbus::BusClient::SubHandle> subscribeTpices;
};


#endif //IOWPAGE_H
