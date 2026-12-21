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

    QSettings set;
    old_io =  set.value("IOWPage/iodev").toString();
    connect(m_ui->ioobj,QOverload<int>::of(&QComboBox::currentIndexChanged),
    this,&IOWPage::on_ioobj_currentIndexChanged);
    connect(m_ui->devOpen,&QPushButton::clicked,
        this,&IOWPage::on_devOpen_clicked);


    // 订阅状态与列表事件：SUB 线程只置脏标志，不直接访问 UI
    subscribeTpices.append(
    m_busClient.subscribe(InterfaceBase::listTopic().toStdString(), [this](const std::string& str, const QJsonObject& obj) {
      //qDebug()<<QString::fromStdString(str)<<obj;
        auto io = obj.value("plug").toArray();
        QList<IOInterface*> io_s;
        for (const auto& var:io)
        {
            const auto & obj = var.toObject();
            const auto raw = static_cast<qint64>(obj.value("id").toDouble());
            if (auto io = reinterpret_cast<IOInterface*>(static_cast<uintptr_t>(raw)))
            {
                if (io->getType() == InterfaceBase::IOInterfaceEnum)
                io_s.append(io);
            }

        }
        setIOobjs(io_s);
    }));
    m_busPollTimer = startTimer(1000);
}

IOWPage::~IOWPage() {
    m_busClient.stop();
    killTimer(m_busPollTimer);
    for (auto & var: subscribeTpices){
        m_busClient.unsubscribe(var);
    };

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
    if (auto io =reinterpret_cast<IOInterface*>(static_cast<uintptr_t>( m_ui->ioobj->currentData().toLongLong())))
    {
        PLUG::Config config = io->_getConfig();
        config.dev = m_ui->port->currentText();
        QJsonParseError parseError;
        QJsonObject obj;
        while (1)
        {
            QJsonDocument doc = QJsonDocument::fromJson(
                config.ch.toUtf8(),
                &parseError
            );
            if (parseError.error != QJsonParseError::NoError) {
                qWarning() << "JSON 解析失败:" << parseError.errorString();
                break;
            }

            if (!doc.isObject()) {
                qWarning() << "JSON 不是对象";
                break;
            }
            obj = doc.object();
            break;
        }

        obj["baud"] = m_ui->baud->currentText().toInt();
        obj["data"] = m_ui->bit->currentText().toInt();
        obj["stop"] = m_ui->stop->currentText().toInt();
        obj["parity"] = m_ui->check->currentText();
        obj["flow"] = m_ui->contrl->currentText();
        //config.ch = QJsonDocument(obj).toJson();
        QJsonObject _c;
        _c["dev"] = config.dev;
        _c["ch"] = obj;
        m_client.publish(IOInterface::setConfigTopic(m_ui->ioobj->currentData().toLongLong()).toStdString(),_c);
        io->_setConfig(config);
        QJsonObject openDev;
        if (io->status() == PLUG::OPEN_STATUS)
            openDev["data"] = PLUG::CLOSE_STATUS;

        else
            openDev["data"] = PLUG::OPEN_STATUS;

        m_client.publish(IOInterface::openTopic(m_ui->ioobj->currentData().toLongLong()).toStdString(),openDev);
    }
    else
    {
        qWarning()<<"not io";
    }
}
void IOWPage::slots_IN_IO_RX(const PLUG::Frame& frame)
{
    m_rFrames.enqueue(frame);
}

void IOWPage::setIOobjs(const QList<IOInterface*>& _objs){

    m_ioObjs = _objs;

    QMetaObject::invokeMethod(this, "upDateIOobj", Qt::BlockingQueuedConnection);
}
void IOWPage::upDateIOobj()
{
    if (m_ui->ioobj->count() &&m_ui->ioobj->currentIndex()>=0)
    {
       // old_io = m_ui->ioobj->currentText();
    }
    m_ui->ioobj->clear();
    for (auto  var:m_ioObjs)
    {
        m_ui->ioobj->addItem(var->getName(),(qlonglong)(var));
    }

    m_ui->ioobj->setCurrentText(old_io);
    if (m_ui->ioobj->count() &&m_ui->ioobj->currentIndex()<0)
    {
        m_ui->ioobj->setCurrentIndex(0);
    }

    //once
    static bool flag = false;
    if (flag == false && m_ioObjs.size())
    {
        QSettings set;
        auto iodev = set.value("IOWPage/iodev","").toString();
        if (iodev.size())
        {
            m_ui->ioobj->setCurrentText(iodev);
            if (m_ui->ioobj->count() &&m_ui->ioobj->currentIndex()<0)
            {
                if (iodev == "aport")
                {
                    QString key = QString("IOWPage/iodev/%1/").arg(iodev);
                    m_ui->port->setCurrentText(set.value(key+"port",m_ui->port->currentText()).toString());
                    m_ui->baud->setCurrentText(set.value(key+"baud","9600").toString());
                    m_ui->bit->setCurrentText(set.value(key+"bit","8").toString());
                    m_ui->stop->setCurrentText(set.value(key+"stop","0").toString());
                    m_ui->check->setCurrentText(set.value(key+"check","NONE").toString());
                    m_ui->contrl->setCurrentText(set.value(key+"flow","NONE").toString());
                }
            }
        }
        flag = true;
    }
}
void IOWPage::ioStatusChanged()
{
    if (auto obj = reinterpret_cast<IOInterface*>(sender())){
        if (m_ui->ioobj->currentData().toLongLong() == (qlonglong)(obj))
        {
            switch (obj->status())
            {
                case PLUG::OPEN_STATUS:
                m_ui->devOpen->setText("关闭");
                m_ui->devOpen->setStyleSheet("background-color: #2ecc71;");
                break;
            case PLUG::CLOSE_STATUS:
            case PLUG::FAIL_STATUS:
           default:
                m_ui->devOpen->setText("打开");
                m_ui->devOpen->setStyleSheet("background-color: #a4b0be;");
                break;
            }
        }
    }
}
void IOWPage::on_ioobj_currentIndexChanged(int index)
{

    if ( m_ui->ioobj->currentIndex()>=0)
    {
        if (auto io =reinterpret_cast<IOInterface*>(static_cast<uintptr_t>( m_ui->ioobj->currentData().toLongLong())))
        {
            connect(io,&IOInterface::statusChanged,this,&IOWPage::ioStatusChanged);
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
            QString name = io->getName();
            //qDebug()<<name<<IOInterface::statusTopic((qlonglong)io);
            if (io->getName() == "aport")
            {
                QSettings set;
                QString key = QString("IOWPage/iodev/%1/").arg(io->getName());
                m_ui->port->setCurrentText(set.value(key+"port",m_ui->port->currentText()).toString());
                m_ui->baud->setCurrentText(set.value(key+"baud","9600").toString());
                m_ui->bit->setCurrentText(set.value(key+"bit","8").toString());
                m_ui->stop->setCurrentText(set.value(key+"stop","0").toString());
                m_ui->check->setCurrentText(set.value(key+"check","NONE").toString());
                m_ui->contrl->setCurrentText(set.value(key+"flow","NONE").toString());
            }
            m_client.subscribe(IOInterface::statusTopic((qlonglong)io).toStdString()
                ,[this,name](const std::string& topic, const QJsonObject& payload)
            {
                    QSettings set;
                    set.setValue("IOWPage/iodev",m_ui->ioobj->currentText());
                    if (name == "aport")
                    {
                        QString key = QString("IOWPage/iodev/%1/").arg(name);
                        set.setValue("IOWPage/iodev",name);
                        set.setValue(key + "port",  m_ui->port->currentText());
                        set.setValue(key + "baud",  m_ui->baud->currentText());
                        set.setValue(key + "bit",   m_ui->bit->currentText());
                        set.setValue(key + "stop",  m_ui->stop->currentText());
                        set.setValue(key + "check", m_ui->check->currentText());
                        set.setValue(key + "flow",  m_ui->contrl->currentText());
                    }
            });
        }
    }
}

// 定时请求快照（pub/sub 模拟请求应答）：
//   publish io/query 并携带一次性 reply topic；对端 publish 到该 topic 即回调。
//   回调运行在 SUB 线程，这里用 invokeMethod 转发到 GUI 线程再刷新 UI。
void IOWPage::on_busPoll_timeout()
{
  m_busClient.request(InterfaceBase::listTopic().toStdString(), QJsonObject(),
      [this](const QJsonObject& reply) {
         // qDebug()<<"reply:"<<reply;
          QMetaObject::invokeMethod(this, [this, reply]() {
          }, Qt::QueuedConnection);
      }, 1000);
}



