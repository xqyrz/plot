//
// Created by 25137 on 26-1-10.
//

#include "interfacebase.h"
#include <QDebug>
#include "../../../common/bus/iobusmanager.h"
InterfaceBase::InterfaceBase(QString head,int _id,QObject* parent):QObject(parent),topicHead(head),id(_id)
{
    m_client.start();

}
const char* InterfaceBase::getSignal(PLUG::OutputType index) const
{
    switch (index)
    {
    case PLUG::OutputType::OUT_IO_TX:return SIGNAL(signals_OUT_IO_TX(const PLUG::Frame&));
    case PLUG::OutputType::OUT_IO_RX:return SIGNAL(signals_OUT_IO_RX(const PLUG::Frame&));
    case PLUG::OutputType::OUT_APP_TX:return SIGNAL(signals_OUT_APP_TX(const PLUG::Frame&));
    case PLUG::OutputType::OUT_APP_RX:return SIGNAL(signals_OUT_APP_RX(const PLUG::Frame&));
    case PLUG::OutputType::OUT_APP_SIGNAL:return SIGNAL(signals_OUT_APP_SIGNAL(const QList<PLUG::_SIGNALS>&));
    case PLUG::OutputType::OUT_Memory:return SIGNAL(signals_OUT_Memory(const QVector<AxfMemorySegment>&));
    default:
        Q_ASSERT(1);
    }
    return nullptr;
}
const char* InterfaceBase::getSlot(PLUG::InputType index) const
{

    switch (index)
    {
    case PLUG::InputType::IN_VIRTUAL_TX:return SLOT(slots_IN_IO_TX(const PLUG::Frame&));
    case PLUG::InputType::IN_IO_TX:return SLOT(slots_IN_IO_TX(const PLUG::Frame&));
    case PLUG::InputType::IN_IO_RX:return SLOT(slots_IN_IO_RX(const PLUG::Frame&));
    case PLUG::InputType::IN_APP_TX:return SLOT(slots_IN_APP_TX(const PLUG::Frame&));
    case PLUG::InputType::IN_APP_RX:return SLOT(slots_IN_APP_RX(const PLUG::Frame&));
    case PLUG::InputType::IN_APP_SIGNAL:return SLOT(slots_IN_APP_SIGNAL(const QList<PLUG::_SIGNALS>&));
    case PLUG::InputType::IN_Memory:return SLOT(slots_IN_Memory(const QVector<AxfMemorySegment>&));
    default:
        Q_ASSERT(1);
    }
    return nullptr;
}


void InterfaceBase::slots_IN_VIRTUAL_TX(const PLUG::Frame&) {}
void InterfaceBase::slots_IN_IO_TX(const PLUG::Frame& frame)
{
    emit signals_OUT_IO_TX(frame);
}
void InterfaceBase::slots_IN_IO_RX(const PLUG::Frame& frame)
{

    emit signals_OUT_IO_RX(frame);
}
void InterfaceBase::slots_IN_APP_TX(const PLUG::Frame& frame)
{
    emit signals_OUT_APP_TX(frame);
}
void InterfaceBase::slots_IN_APP_RX(const PLUG::Frame& frame)
{
    emit signals_OUT_APP_RX(frame);
}
void InterfaceBase::slots_IN_APP_SIGNAL(const QList<PLUG::_SIGNALS>& _signals)
{
    emit signals_OUT_APP_SIGNAL(_signals);
}

void InterfaceBase::slots_IN_Memory(const QVector<AxfMemorySegment>& memory)
{
    emit signals_OUT_Memory(memory);
}
