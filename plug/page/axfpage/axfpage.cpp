//
// Created by 25137 on 2026/10/11.
//

#include "axfpage.h"
#include "AxfUI.h"
#include "io/iointerface.h"
#include "jlink/ajlinkarm.h"
#include "plug/ioapp/ioappinterface.h"
#include <QComboBox>
AxfPage::AxfPage(QWidget* parent):
    PageBase(parent)
{
    ui()->deleteLater();
    m_ui = new AxfUI(parent);
    m_inputPorts << PLUG::InputType::IN_Memory;
    m_outputPorts << PLUG::OutputType::OUT_APP_SIGNAL;


    connect(aui(),&AxfUI::configJlink,this,[this]()
    {
        auto m = this->aui()->memory();
        QJsonObject obj;
        QJsonArray array;
        for (auto const& var:m)
        {
            QJsonObject a;
            a["addr"] = double( var.start());
            a["size"] = double( var.size());
            array.append(a);
        }
        obj["readMemory"] = array;
        m_client.publish(AJLinkArm::readConfigTopic(
        this->aui()->jlinkdev()->currentData().toLongLong()
            ).toStdString(),obj);
    });



    m_busClient.subscribe(InterfaceBase::listTopic().toStdString(), [this](const std::string& str, const QJsonObject& obj) {
      //  qDebug()<<QString::fromStdString(str)<<obj;
        auto io = obj.value("plug").toArray();
        QList<IOInterface*> io_s;
        for (const auto& var:io)
        {
            const auto & obj = var.toObject();
            const auto raw = static_cast<qint64>(obj.value("id").toDouble());
            if ( auto jlinkIo = reinterpret_cast<IOInterface*>(static_cast<uintptr_t>(raw)))
            {
                if (jlinkIo->getName() == "aJlinkArm")
                {
                    io_s.append(jlinkIo);
                }
            }

        }
        _setJlinkobjs(io_s);
    });
}
void AxfPage::upDateIOobj()
{
    QString old_io;
    if (aui()->jlinkdev()->count() &&aui()->jlinkdev()->currentIndex()>=0)
    {
        old_io = aui()->jlinkdev()->currentText();
    }
    aui()->jlinkdev()->clear();
    for (auto & var:m_ioObjs)
    {
        aui()->jlinkdev()->addItem(var->getName(),reinterpret_cast<qlonglong>(var));
    }

    aui()->jlinkdev()->setCurrentText(old_io);
    if (aui()->jlinkdev()->count() &&aui()->jlinkdev()->currentIndex()<0)
    {
        aui()->jlinkdev()->setCurrentIndex(0);
    }
}

void AxfPage::slots_IN_Memory(const QVector<AxfMemorySegment>& memory)
{
    QList<PLUG::_SIGNALS> sigs;
    PLUG::_SIGNALS sig =getSignalData();
   sig.time = zeroTime().msecsTo(QDateTime::currentDateTime())/1000.0;
   // qDebug()<<sig.time;
    for (auto &var:memory)
    {
        auto _sigs =aui()->model()->resolveMemory(var);
        for (auto& _sig:_sigs)
        {
            if (_sig.value > 4e9)continue;
            sig.value = _sig.value;
            sig.name = _sig.name.toStdString();
            sig.id = _sig.address;
            sigs.append(sig);
        }
    }
    if (sigs.size())
    {
        emit signals_OUT_APP_SIGNAL(sigs);
    }
    PageBase::slots_IN_Memory(memory);
}


void AxfPage::_setJlinkobjs(QList<IOInterface*> _objs)
{
    m_ioObjs = _objs;

    QMetaObject::invokeMethod(this, "upDateIOobj", Qt::QueuedConnection);
}

AxfUI* AxfPage::aui()
{
    return qobject_cast<AxfUI*>(m_ui);
}
