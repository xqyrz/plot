//
// Created by 25137 on 26-3-13.
//

// You may need to build the project (run Qt uic code generator) to get "ui_IOWPage.h" resolved

#include "iowpage.h"
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QTextStream>
#include "../../../common/bus/msgbus.h"
#include "../../../common/plug/io/iointerface.h"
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

    QSettings set;
    old_io =  set.value("IOWPage/io").toString();
    connect(m_ui->ioobj,QOverload<int>::of(&QComboBox::currentIndexChanged),this,&IOWPage::on_ioobj_currentIndexChanged);

    // ==== 接入进程内消息总线（topic pub/sub）====
    m_busClient.start();
    // 订阅状态与列表事件：SUB 线程只置脏标志，不直接访问 UI
    m_busClient.subscribe("io/status", [this](const std::string& str, const QJsonObject& obj) {
        qDebug()<<QString::fromStdString(str)<<obj;
    });
    m_busClient.subscribe("io/list", [this](const std::string& str, const QJsonObject& obj) {
       qDebug()<<QString::fromStdString(str)<<obj;
        auto io = obj.value("io").toArray();
        QList<IOInterface*> io_s;
        for (const auto& var:io)
        {
            const auto & obj = var.toObject();
            const auto raw = static_cast<qint64>(obj.value("id").toDouble());
            io_s.append(reinterpret_cast<IOInterface*>(static_cast<uintptr_t>(raw)));
        }
        setIOobjs(io_s);
    });
    m_busPollTimer = startTimer(1000);
}

IOWPage::~IOWPage() {
    m_busClient.stop();
    killTimer(m_busPollTimer);
    delete m_ui;
}
void IOWPage::timerEvent(QTimerEvent* event) {
    if (m_busPollTimer == event->timerId())
    {
        if (!m_ui->ioobj->count())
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

    m_ioObjs = _objs;
    if (m_ui->ioobj->count() &&m_ui->ioobj->currentIndex()>=0)
    {
        old_io = m_ui->ioobj->currentText();
        m_ui->ioobj->clear();

    }
    for (auto & var:m_ioObjs)
    {
        m_ui->ioobj->addItem(var->getName(),reinterpret_cast<qlonglong>(var));
    }

    m_ui->ioobj->setCurrentText(old_io);
    if (m_ui->ioobj->count() &&m_ui->ioobj->currentIndex()<0)
    {
        m_ui->ioobj->setCurrentIndex(0);
    }
}
void IOWPage::on_ioobj_currentIndexChanged(int index)
{
    QSettings set;
    set.setValue("IOWPage/io",m_ui->ioobj->currentText());
    if ( m_ui->ioobj->currentIndex()>=0)
    {
        auto io =reinterpret_cast<IOInterface*>(static_cast<uintptr_t>( m_ui->ioobj->currentData().toLongLong()));
        m_ui->port->clear();
        auto config = io->getConfig();
        auto old_com =m_ui->port->currentText();
        for (auto&var:config)
        {
            if (std::get<1>(var) == "COM")
            {
                m_ui->port->addItems(std::get<2>(var).toStringList());
            }
        }
        m_ui->port->setCurrentText(old_com);
        if (m_ui->port->currentIndex()<0 && m_ui->port->count()>0)
        {
            m_ui->port->setCurrentIndex(0);
        }
    }
}

// 定时请求快照（pub/sub 模拟请求应答）：
//   publish io/query 并携带一次性 reply topic；对端 publish 到该 topic 即回调。
//   回调运行在 SUB 线程，这里用 invokeMethod 转发到 GUI 线程再刷新 UI。
void IOWPage::on_busPoll_timeout()
{
  m_busClient.request("io/list", QJsonObject(),
      [this](const QJsonObject& reply) {
         // qDebug()<<"reply:"<<reply;
          QMetaObject::invokeMethod(this, [this, reply]() {
          }, Qt::QueuedConnection);
      }, 1000);
}



