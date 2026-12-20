// Copyright (C) 2023-2024 Stdware Collections (https://www.github.com/stdware)
// Copyright (C) 2021-2023 wangwenx190 (Yuhang Zhao)
// SPDX-License-Identifier: Apache-2.0

#include <QtWidgets/QApplication>

#include "SRC/log/sflogger.hpp"
#include "interface/manageinterface.h"
#include "mainwindow.h"
#include "../common/bus/iobusmanager.h"
Q_DECLARE_METATYPE(QList<PLUG::Frame>)
int main(int argc, char *argv[]) {
    qputenv("QT_WIN_DEBUG_CONSOLE", "attach");
    qputenv("QSG_INFO", "1");
    qputenv("QT_WIDGETS_HIGHDPI_DOWNSCALE", "1");
    qputenv("QT_WIDGETS_RHI", "1");
    qputenv("QSG_RHI_BACKEND", "d3d12");
    qputenv("QSG_RHI_HDR", "scrgb");
    qputenv("QT_QPA_DISABLE_REDIRECTION_SURFACE", "1");
    QCoreApplication::setOrganizationName("XQYR");
    QCoreApplication::setApplicationName("APP");
    SfLogger::instance("APP");
    qRegisterMetaType<QList<PLUG::Frame>>("QList<IO::Frame>");
    qRegisterMetaType<QItemSelection>("QItemSelection");//TODO:未来的熊，你要找到哪里在

    qInstallMessageHandler(SfLogger::customMessageHandler);

    QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
    // 1. 全局缩放使能
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    // 2. 适配非整数倍缩放
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication a(argc, argv);
    ManageInterface::instance();

    // 启动进程内消息总线：注入 IOInterface 扫描器并开启 topic 路由器（broker）。
    // 各节点通过 pub/sub 按 topic 通信；并存保留原有 MDB + fun(IOOBJS) 机制。
    auto* bus = IOBusManager::instance();
    bus->start();

    MainWindow w;
    w.show();

    return a.exec();
}
