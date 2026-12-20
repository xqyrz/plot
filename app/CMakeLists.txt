cmake_minimum_required(VERSION 3.16)
set(APP_NAME app)
file(GLOB_RECURSE SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/*.qrc"
)
#set(QWindowKit_DIR ${CMAKE_INSTALL_PREFIX}/lib/cmake/QWindowKit)
#find_package(QWindowKit COMPONENTS Core Widgets REQUIRED)
include_directories(${CMAKE_SOURCE_DIR}/shared ${CMAKE_SOURCE_DIR}/src )
message("--PlugBase_SRC_FILES_H ${PlugBase_SRC_FILES_H}")
add_executable(${APP_NAME} ${SRC_FILES}
        #${PlugBase_SRC_FILES_H}
        #${IO_SRC_FILES_H}
        #${IOAPP_SRC_FILES_H}
        #${PAGE_SRC_FILES_H}
        ${BUS_PATH}/bus.h
        ${BUS_PATH}/bus.cpp
        # 公共接口类（InterfaceBase / PageBase / IOInterface ...）统一由 plugcommon.dll 提供
        # ---- 进程内消息总线（nng + JSON，iomsg.h 为 header-only，无需 .pb.cc）----
        ${BUS_PATH}/iomsg.h
        ${BUS_PATH}/iobusmanager.cpp
)

# 链接公共接口库，并把 plugcommon.dll 拷到 app.exe 同目录
plug_target_link_common(${APP_NAME})

target_link_libraries(${APP_NAME}
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Sql
        Qt${QT_VERSION_MAJOR}::PrintSupport
        QWindowKit::Core
        QWindowKit::Widgets
        qtadvanceddocking-qt${QT_VERSION_MAJOR}
        QtNodes
        QtPropertyBrower
        mdb::mdb
        nng
)
target_include_directories(${APP_NAME}
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${IO_PATH}
        ${IOAPP_PATH}
        ${CMAKE_SOURCE_DIR}/common/bus
        ${CMAKE_SOURCE_DIR}/lib/nng/include
)
target_compile_definitions(${APP_NAME}
        PRIVATE
        PROJECT_NAME="${APP_NAME}"
)

install(TARGETS ${APP_NAME}
        ARCHIVE DESTINATION bin     # 静态库 (.a / .lib)
        LIBRARY DESTINATION bin     # 共享库 (.so / .dll)
        RUNTIME DESTINATION bin
)
