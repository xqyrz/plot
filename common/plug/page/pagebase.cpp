//
// Created by 25137 on 26-2-10.
//

#include "pagebase.h"
#include <QWidget>

PageBase::PageBase(QWidget* parent):InterfaceBase("page",0,parent)
{
    m_type =  PageBaseEnum;
    // ==== 接入进程内消息总线（topic pub/sub）====
    m_busClient.start();
    ui()->setParent(parent);
}
PageBase::~PageBase()
{
    ui()->deleteLater();
}

QWidget* PageBase::ui()
{
    if (m_ui == nullptr)
    {
        m_ui = new QWidget(qobject_cast<QWidget*>( this->parent()));
    }
    return m_ui;
}
