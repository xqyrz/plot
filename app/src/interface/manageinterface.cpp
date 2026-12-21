//
// Created by 25137 on 2026/10/10.
//

#include "manageinterface.h"
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QLibrary>
#include <QPluginLoader>
#include <QJsonObject>
#include <QJsonArray>
#include <QtNodes/NodeDelegateModelRegistry>
#include <QtNodes/DataFlowGraphModel>
#include "../../../common/plug/io/iointerface.h"
#include "../../../common/plug/ioapp/ioappinterface.h"
#include "../../../common/plug/page/pagebase.h"
#include "page/node/signalinterface.h"
#include "iobusmanager.h"
#include "manageinterface.h"


using namespace  QtNodes;

static PlugData dealPlug( QPluginLoader* pluginLoader)
{
    PlugData plugData;
    // 获取元数据（名称、版本、依赖）
    QJsonObject meta = pluginLoader->metaData();

    auto json = meta.value("MetaData").toObject();
    auto iid = meta.value("IID").toString();
    plugData.name = meta.value("className").toString();
    plugData.date = json["date"].toString();
    plugData.fileName = pluginLoader->fileName();


    if (iid == IOInterface_Id)
    {

        plugData.type = PLUG::Type::IO;
    }
    else if (iid == IOAPPInterface_Id)
    {

        plugData.type = PLUG::Type::IOAPP;
    }
    else if (iid == PageBase_Id)
    {
        plugData.type = PLUG::Type::VIEW;
    }
    else
    {
        qWarning() <<"not load plugin"<<pluginLoader->fileName();
        return{};
    }
    auto obj =static_cast<InterfaceBase*>( pluginLoader->instance());
    if (obj)
    {
        plugData.in = obj->inputPorts();
        plugData.out = obj->outputPorts();

    }
    if (!pluginLoader->unload())
    {
        qWarning() << "unload failed:" << pluginLoader->errorString();
    }
    return plugData;
}


QList<QWidget*> ManageInterface::wigets() const
{
    QList<QWidget*> widges;
    auto ids =dataFlowGraphModel->allNodeIds();

    for (auto id:ids)
    {
        auto node_plug_obj =(qvariant_cast<BaseModel*>(dataFlowGraphModel->nodeData(id,NodeRole::PlugPtr)));
        if (auto page = dynamic_cast<PageBase*>(node_plug_obj->obj()))
        {
            if (page->getType() != InterfaceBase::PageBaseEnum)continue;
       //     qDebug()<<page<<page->ui();
            widges.append(page->ui());
        }
    }
   // qDebug()<<widges;
    return widges;
}

void ManageInterface::timerEvent(QTimerEvent* event)
{

//
}
ManageInterface::ManageInterface(QObject* parent):
QObject(parent)

{
    //NODE:XIONG 加载插件
    startTimer(500);
    QDir dir(QCoreApplication::applicationDirPath());
    dir.cdUp();
    auto plugins = dir.absolutePath() + "/plugins";
    QCoreApplication::addLibraryPath(plugins);
    // qInfo() <<plugins<<"libraryPaths "<< QCoreApplication::libraryPaths();
    QDir path = QDir(plugins);
    foreach (QFileInfo info, path.entryInfoList(QDir::Files | QDir::NoDotAndDotDot))
    {
        // plugins 目录里除了插件，还可能有插件私有的依赖库（nngd.dll / plugcommond.dll 等），
        // 只处理动态库，且先确认它确实导出了 Qt 插件入口点，避免把依赖库当插件解析
        auto ok = info.fileName().contains("d.dll");
//#ifdef QT_DEBUG
//   if (!ok) continue;
//#else
//        if (ok) continue;
//#endif


        if (!QLibrary::isLibrary(info.fileName()))
            continue;

        {
            QLibrary probe(info.absoluteFilePath());
            if (!probe.load())
            {
                qWarning() << info.absoluteFilePath() << probe.errorString();
                continue;
            }
            const bool isQtPlugin = probe.resolve("qt_plugin_instance") != nullptr;
            probe.unload();
            if (!isQtPlugin)
            {
                qDebug() << "skip dependency library:" << info.fileName();
                continue;
            }
        }

        QPluginLoader pluginLoader(info.absoluteFilePath());
        if (pluginLoader.load())
        {
            // 获取元数据（名称、版本、依赖）
            QJsonObject meta = pluginLoader.metaData();
#ifdef QT_DEBUG
            if (!meta.value("debug").toBool())continue;
#else
            if (meta.value("debug").toBool())continue;
#endif
            auto json = meta.value("MetaData").toObject();
            auto iid = meta.value("IID").toString();
            auto className = meta.value("className").toString();
            auto date = json["date"].toString();
            qInfo() << QString("load:[%1]  %2 %3:%4  ").arg(date,info.baseName(), iid, className);
            // 访问感兴趣的接口
            addPlug(&pluginLoader);
        }
        else
        {
            qWarning() <<info.absoluteFilePath()<< pluginLoader.errorString();
        }
    }


    m_registry =  _registerDataModels();
    dataFlowGraphModel = (new DataFlowGraphModel(m_registry));
    connect(dataFlowGraphModel,&DataFlowGraphModel::configClicked,this,[this](NodeId const id)
    {
       emit configClicked(dataFlowGraphModel->nodeData(id,NodeRole::PlugPtr).value<BaseModel*>());
    });



    IOBusManager::instance()->setReplay(InterfaceBase::listTopic().toStdString(),
        [this](const std::string& topic, const QJsonObject& payload)-> QJsonObject
    {
        emitList();
        return {};
    });
}




ManageInterface* ManageInterface::instance(QObject* parent)
{
    static ManageInterface instance(parent);
    return &instance;
}

QList<InterfaceBase*> ManageInterface::scanIOInterfaces() const
{
    QList<InterfaceBase*> result;
    if (!dataFlowGraphModel) return result;

    const auto ids = dataFlowGraphModel->allNodeIds();
    for (auto id : ids) {
        auto* node = qvariant_cast<BaseModel*>(dataFlowGraphModel->nodeData(id, NodeRole::PlugPtr));
        if (!node || node->type() != BaseModel::IO_TYPE) continue;
        if (auto* io = dynamic_cast<InterfaceBase*>(node->obj())) {
            result.append(io);
        }
    }
    return result;
}
void ManageInterface::emitList()
{
    QList<InterfaceBase*> result;
    const auto ids = dataFlowGraphModel->allNodeIds();

    for (auto id : ids) {
        auto* node = qvariant_cast<BaseModel*>(dataFlowGraphModel->nodeData(id, NodeRole::PlugPtr));
        if (auto* io = dynamic_cast<InterfaceBase*>(node->obj())) {
            result.append(io);
        }
    }
    IOBusManager::instance()->push_InterfaceListUpdate(result);
}
void ManageInterface::addPlug( QPluginLoader* pluginLoader)
{
    auto plugData = dealPlug(pluginLoader);

    if (plugs.contains(plugData))return;
    plugs.append(plugData);
}



std::shared_ptr<NodeDelegateModelRegistry> ManageInterface::_registerDataModels()
{
    auto ret = std::make_shared<NodeDelegateModelRegistry>();

    for (auto var:BaseModel::inputTypeMap){
        SignalInterface signalInterface(BaseModel::inputTypeMap.key(var));
        auto inPort = INNodeData(var);
        QList<PLUG::InputType> in;
        for (int i = 0; i < 5; ++i)
        {
            in.append(BaseModel::inputTypeMap.key(var));
        }

        QList<PLUG::OutputType> out;
        auto key = BaseModel::inputTypeMap.key(var);
        out.append(BaseModel::inputTOoutput.value(key));
        ret->registerModel<BaseModel>(
        [name = inPort.type().name, in =in, out = out, nodeType=BaseModel::SIGNAL_TYPE]() {
            return std::make_unique<BaseModel>(name,nodeType, name, in, out);
        },
       PLUG::TypeStr(PLUG::Type::SIGNAL)
    );
    }

    for (auto  var :plugs) {
        auto nodeType = BaseModel::PLUG_TO_NODE_TYPE(var.type);  // 恢复类型映射
        // 用插件信息区分注册名，避免互相覆盖

        ret->registerModel<BaseModel>(
            [plugPath=var.fileName, name = var.name, in = var.in, out = var.out, nodeType]() {
                return std::make_unique<BaseModel>(plugPath,nodeType, name, in, out);
            },
           PLUG::TypeStr(var.type)
        );
    }

    return ret;
}