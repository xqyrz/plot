//
// Created by 25137 on 2026/10/11.
//

#include "axfpage.h"
#include "AxfUI.h"
#include "io/iointerface.h"
AxfPage::AxfPage(QWidget* parent):
    PageBase(parent)
{
    ui()->deleteLater();
    m_ui = new AxfUI(parent);
    m_inputPorts << PLUG::InputType::IN_IO_RX;
    m_outputPorts << PLUG::OutputType::OUT_APP_SIGNAL;

    m_busClient.subscribe("plug/list", [this](const std::string& str, const QJsonObject& obj) {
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
}
