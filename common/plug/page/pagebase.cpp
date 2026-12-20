//
// Created by 25137 on 26-2-10.
//

#include "pagebase.h"
#include <QWidget>

PageBase::PageBase(QWidget* parent):InterfaceBase("page",parent)
{
    m_type =  PageBaseEnum;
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
