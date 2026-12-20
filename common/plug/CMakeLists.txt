cmake_minimum_required(VERSION 3.16)
# 公共接口库：InterfaceBase / PageBase / IOInterface / IOAPPInterface
# app 与所有插件统一链接本库，全工程只保留一份 QMetaObject 与 vtable
project(plugcommon VERSION 0.1 LANGUAGES CXX)

add_library(${PROJECT_NAME} SHARED
        interfacebase.cpp
        interfacebase.h
        interfacecommon.h
        plugcommon_export.h
        page/pagebase.cpp
        page/pagebase.h
        io/iointerface.h
        ioapp/ioappinterface.cpp
        ioapp/ioappinterface.h
)

# 只有编译本库时才是 dllexport，消费方链接后自动 dllimport
target_compile_definitions(${PROJECT_NAME} PRIVATE PLUGCOMMON_LIBRARY)

# PUBLIC：消费方链接本库即自动获得这些头文件搜索路径
target_include_directories(${PROJECT_NAME}
        PUBLIC
        ${CMAKE_SOURCE_DIR}/common
        ${CMAKE_SOURCE_DIR}/common/plug
        ${CMAKE_SOURCE_DIR}/common/bus
        ${CMAKE_SOURCE_DIR}/lib/nng/include
)

# nng 必须是同一个 nngd.dll（inproc 才能跨模块连通），这里只用 PUBLIC 传递，不重复静态链接
target_link_libraries(${PROJECT_NAME}
        PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
        nng
)

install(TARGETS ${PROJECT_NAME}
        ARCHIVE DESTINATION lib
        LIBRARY DESTINATION lib
        RUNTIME DESTINATION bin
)
# 插件 DLL 安装到 plugins/，运行时同样需要 plugcommon.dll，因此再装一份
install(TARGETS ${PROJECT_NAME}
        RUNTIME DESTINATION plugins
)
