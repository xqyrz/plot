//
// plugcommon 共享库导出宏
//
// 公共接口类（InterfaceBase / PageBase / IOInterface / IOAPPInterface）统一编译进
// plugcommon.dll，全工程只保留一份元对象（staticMetaObject）与 vtable。
//
//   plugcommon 自身编译时定义 PLUGCOMMON_LIBRARY -> Q_DECL_EXPORT
//   其他目标（app 与各插件）链接该库后自动为 Q_DECL_IMPORT
//
#ifndef PLUGCOMMON_EXPORT_H
#define PLUGCOMMON_EXPORT_H

#include <QtCore/QtGlobal>

#if defined(PLUGCOMMON_LIBRARY)
#  define PLUGCOMMON_EXPORT Q_DECL_EXPORT
#else
#  define PLUGCOMMON_EXPORT Q_DECL_IMPORT
#endif

#endif // PLUGCOMMON_EXPORT_H
