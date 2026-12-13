//
// Created by 25137 on 26-3-13.
//

// You may need to build the project (run Qt uic code generator) to get "ui_IOWPage.h" resolved

#include "iowpage.h"
#include <QDebug>
#include <QFile>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextStream>
#include "../../../common/plug/io/iointerface.h"
#include "../../../common/bus/msgbus.h"
#include "ui_iowpage.h"
IOWPage::IOWPage(QWidget *parent) :
    PageBase(parent), m_ui(new Ui::IOWPage) {
     m_rTimer = startTimer(50);
    QFile file(":/iowpage/rec/defalut.qss");
    m_inputPorts << PLUG::InputType::IN_IO_RX;
    m_outputPorts << PLUG::OutputType::OUT_IO_TX;
    // 以只读方式打开文件（资源文件/本地文件都支持）
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
    }
    QTextStream stream(&file);
    ui()->setStyleSheet(stream.readAll());

    m_ui->setupUi(ui());
    m_ui->splitter->setHandleWidth(4);
    m_ui->splitter_2->setHandleWidth(4);
    m_ui->clearR->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_ui->clearT->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    // 【关键设置】关闭自动换行
    m_ui->textBrowser->setLineWrapMode(QTextBrowser::NoWrap);

    // 可选：显示水平滚动条（不换行后内容超长会需要横向滚动）
    m_ui->textBrowser->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_ui->textBrowser->setLineWrapMode(QTextEdit::WidgetWidth);
    m_ui->textBrowser->setWordWrapMode(QTextOption::WrapAnywhere);
    m_funs.insert(keyStr(IOOBJS),[this](const void*  data)
    {
        auto _d =static_cast<const QList<IOInterface*>*>(data);
        if (_d)setIOobjs(*_d);
    });

    // ==== 接入进程内消息总线（topic pub/sub）====
    m_busClient.start();
    // 订阅状态与列表事件：SUB 线程只置脏标志，不直接访问 UI
    m_busClient.subscribe("io/status", [this](const std::string&, const QJsonObject&) {
        m_busDirty.store(true);
    });
    m_busClient.subscribe("io/list", [this](const std::string&, const QJsonObject&) {
        m_busDirty.store(true);
    });
    m_busPollTimer = startTimer(500);   // 每 500ms 用 request 拉取一次快照
}

IOWPage::~IOWPage() {
    m_busClient.stop();
    killTimer(m_busPollTimer);
    delete m_ui;
}
void IOWPage::timerEvent(QTimerEvent* event) {
    if (m_busPollTimer == event->timerId())
    {
        on_busPoll_timeout();
        return;
    }
    if (m_rTimer == event->timerId())
    {
        auto size = m_rFrames.size();
        QString s;
        for (int i = 0; i < size; ++i)
        {
            m_ui->tableIO->addRow(m_rFrames.at(i));
           
            //s.append(m_rFrames.at(i).data);
        }
       // m_ui->textBrowser->insertPlainText(s);//TODO：性能不行
        //if (m_ui->tableIO->updateFlag())
        //{
        //    QScrollBar *scrollBar = m_ui->textBrowser->verticalScrollBar();
        //    scrollBar->setValue(scrollBar->maximum());
        //}
        m_rFrames.clear();
    }
}

void IOWPage::on_devOpen_clicked()
{
    if (fun)
    {
        QJsonObject obj;
        obj[KEY] = CONFIG_KEY;
        QJsonObject data;
        data["port"] = m_ui->port->currentText();
        // data["baud"]=
    }
    else
    {
        qWarning() << "not set callback";
    }
}
void IOWPage::slots_IN_IO_RX(const PLUG::Frame& frame)
{
    m_rFrames.enqueue(frame);

}

void IOWPage::setIOobjs(const QList<IOInterface*>& _objs){
    ioObjs = _objs;
    m_ui->ioobj->clear();
    for (auto & var:ioObjs)
    {
        m_ui->ioobj->addItem(var->getName(),reinterpret_cast<qlonglong>(var));
    }
}

// 定时请求快照（pub/sub 模拟请求应答）：
//   publish io/query 并携带一次性 reply topic；对端 publish 到该 topic 即回调。
//   回调运行在 SUB 线程，这里用 invokeMethod 转发到 GUI 线程再刷新 UI。
void IOWPage::on_busPoll_timeout()
{
    (void)m_busDirty.load();
    m_busClient.request("io/query", QJsonObject(),
        [this](const QJsonObject& reply) {
            m_busDirty.store(false);
            QMetaObject::invokeMethod(this, [this, reply]() {
                on_busReply(reply);
            }, Qt::QueuedConnection);
        }, 1000);
}

// request 应答到达（GUI 线程）：解析 JSON 快照并刷新 UI
void IOWPage::on_busReply(const QJsonObject& reply)
{
    const bus::IOQueryResult result = bus::IOQueryResult::fromJson(reply);
    applySnapshot(result);
}

// 将 JSON 快照刷新到 UI：下拉框显示 "名称 [状态]"，itemData 存实例地址
void IOWPage::applySnapshot(const bus::IOQueryResult& result)
{

    // 记录当前选中项，刷新后尽量保持
    const quint64 currentPtr = m_ui->ioobj->currentData().toULongLong();

    QSignalBlocker blocker(m_ui->ioobj);
    m_ui->ioobj->clear();
    int selectIndex = -1;
    for (int i = 0; i < result.objects.size(); ++i) {
        const bus::IOObjInfo& info = result.objects.at(i);
        const QString label = info.name + QString(" [") + info.statusText + QString("]");
        const quint64 ptr = info.ptr;
        m_ui->ioobj->addItem(label, QVariant::fromValue<qlonglong>(static_cast<qlonglong>(ptr)));
        if (ptr == currentPtr) selectIndex = i;
    }
    if (selectIndex >= 0) m_ui->ioobj->setCurrentIndex(selectIndex);

    // 状态标签显示实例数量（首个实例的 m_status 一并给出，便于直观验证）
    QString status = QString("IO 实例: %1").arg(result.objects.size());
    if (!result.objects.isEmpty()) {
        const bus::IOObjInfo& first = result.objects.first();
        status += QString(" | %1 : %2").arg(first.name).arg(first.statusText);
    }
    m_ui->status->setText(status);
}

