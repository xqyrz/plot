cmake_minimum_required(VERSION 3.16)
project(plot VERSION 0.1 LANGUAGES CXX)
set(CMAKE_NO_SYSTEM_FROM_IMPORTED TRUE)
add_compile_options(
        $<$<CXX_COMPILER_ID:MSVC>:/utf-8>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-finput-charset=UTF-8>
)

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake" ${CMAKE_MODULE_PATH})
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
# 设置运行时路径
if(WIN32)
    # 添加 Qt DLL 目录到运行时路径
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /LIBPATH:\"C:/Qt/5.15.2/msvc2019_64/bin\"")
    
    # 复制 Qt DLL 到输出目录（构建时自动复制）
    # 根据需要添加其他 Qt DLL
endif()

if(BUILD_DEBUG_POSTFIX_D)
    set(CMAKE_DEBUG_POSTFIX "d")
    set(CMAKE_RELEASE_POSTFIX "")
    set(CMAKE_RELWITHDEBINFO_POSTFIX "rd")
    set(CMAKE_MINSIZEREL_POSTFIX "s")
endif()


message("CMAKE_SYSTEM_NAME ${CMAKE_SYSTEM_NAME}")
message("CMAKE_SYSTEM_PROCESSOR ${CMAKE_SYSTEM_PROCESSOR}")
message("CMAKE_CXX_COMPILER_ID ${CMAKE_CXX_COMPILER_ID}")
message("CMAKE_SIZEOF_VOID_P ${CMAKE_SIZEOF_VOID_P}")
#set(CMAKE_GENERATOR_TOOLSET "v14.29" CACHE STRING "MSVC toolset")

if (CMAKE_SYSTEM_NAME MATCHES "Emscripten")
elseif(CMAKE_SYSTEM_NAME MATCHES "Windows")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU")
        if(CMAKE_SIZEOF_VOID_P MATCHES "8")
            set(CMAKE_PREFIX_PATH C:/Qt/5.15.2/mingw81_64)
        endif()
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
        if(CMAKE_SIZEOF_VOID_P MATCHES "8")
            set(CMAKE_PREFIX_PATH C:/Qt/5.15.2/msvc2019_64)
        endif()
    endif ()
elseif (CMAKE_SYSTEM_NAME MATCHES "Linux")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU")
        if(CMAKE_SIZEOF_VOID_P MATCHES "8")
            set(CMAKE_PREFIX_PATH /home/hw/Qt/5.15.2/gcc_64)
            find_package(OpenGL REQUIRED)
        endif()
    endif()
elseif (CMAKE_SYSTEM_NAME MATCHES "Android")
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        if(CMAKE_SIZEOF_VOID_P MATCHES "8")
            set(CMAKE_PREFIX_PATH C:/Qt/6.8.3/android_arm64_v8a)
        endif()
    endif()
else()
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
        set(CMAKE_PREFIX_PATH C:/Qt/5.15.2/mingw81_64)
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64")

    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "arm")
        set(CMAKE_PREFIX_PATH C:/Qt/5.15.2/mingw81_64)
    elseif (CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
        set(SYSTEM_NAME arm64)
    else()
        set(SYSTEM_NAME win32)
        set(CMAKE_PREFIX_PATH C:/Qt/5.15.2/mingw81_64)
    endif()
endif()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(LIB_SUFF d)
endif()






# ========== 封装函数：给目标附加VS调试环境（重点！） ==========
function(target_set_qt_debug_env target_name)
    set(QT_BIN        "${QT_ROOT}/bin")
    set(QT_PLATFORMS  "${QT_ROOT}/plugins/platforms")
    # VS_DEBUGGER_ENVIRONMENT 换行用 \n；变量用 %PATH% 这种windows风格
    set(debug_env
"PATH=${QT_BIN};%PATH%
QT_QPA_PLATFORM_PLUGIN_PATH=${QT_PLATFORMS}"
    )
    set_target_properties(${target_name} PROPERTIES
        VS_DEBUGGER_ENVIRONMENT "${debug_env}"
    )
endfunction()



message("CMAKE_PREFIX_PATH ${CMAKE_PREFIX_PATH}")
set(Protobuf_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/common/bus/protoc")
#find_package(Protobuf REQUIRED)
#if (Protobuf_FOUND)
#    message(STATUS "Protobuf found: ${Protobuf_VERSION}")
#    message(STATUS "Protobuf include dir: ${Protobuf_INCLUDE_DIRS}")
#    message(STATUS "Protobuf library: ${Protobuf_LIBRARIES}")
#    message(STATUS "Protoc path: ${Protobuf_PROTOC_EXECUTABLE}")
#endif()
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS
        Core Gui Widgets PrintSupport OpenGL Quick QuickWidgets Sql Concurrent Svg Network )
find_package(Qt${QT_VERSION_MAJOR}  REQUIRED COMPONENTS
        Core Gui Widgets PrintSupport OpenGL Quick QuickWidgets Sql Concurrent Svg Network )
if(${QT_VERSION_MAJOR}  EQUAL 6)
    find_package(Qt${QT_VERSION_MAJOR}  REQUIRED COMPONENTS GuiPrivate)
endif ()
#message(STATUS "OpenGL include dir: ${OPENGL_INCLUDE_DIR}")
#message(STATUS "OpenGL libraries : ${OPENGL_gl_LIBRARY} ${OPENGL_glu_LIBRARY}")
# 添加子目录
set(BUS_PATH "${CMAKE_CURRENT_SOURCE_DIR}/common/bus")
message("CMAKE_CURRENT_SOURCE_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/install/include")
include_directories(
        ${CMAKE_CURRENT_SOURCE_DIR}/common
        ${CMAKE_CURRENT_SOURCE_DIR}/common/bus/protoc/include
        ${CMAKE_CURRENT_SOURCE_DIR}/plug/page/plot
        ${CMAKE_CURRENT_SOURCE_DIR}/plug/io
        lib/QtPropertyBrowser
)


file(GLOB PlugBase_SRC_FILES_H
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/*.h"
)
file(GLOB  PlugBase_SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/*.h"
)

file(GLOB IO_SRC_FILES_H
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/io/*.h"
)
file(GLOB IO_SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/io/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/io/*.h"
)

file(GLOB IOAPP_SRC_FILES_H
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/ioapp/*.h"
)
file(GLOB IOAPP_SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/ioapp/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/ioapp/*.h"
)

file(GLOB PAGE_SRC_FILES_H
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/page/*.h"
)
file(GLOB PAGE_SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/page/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/plug/page/*.h"
)

set(PLUG_INCLUDE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/common/plug)




set(OpenCV_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/lib/opencv")
# find_package 需要指向lib目录
set(OpenCV_DIR "${OpenCV_ROOT}/x64/vc16/lib")
message("${OpenCV_DIR}")
find_package(OpenCV REQUIRED)






# ============ IDE 解决方案文件夹分组（只做一级分类）============
# 顶层已开启 USE_FOLDERS（见文件开头）。
# CMAKE_FOLDER 会在 add_subdirectory 时被子目录继承，并在其中创建的目标上
# 写入 FOLDER 属性（VS 里即体现为"运行/调试配置"和解决方案资源管理器中的文件夹）。
# 每个大类只设一次，子目录内不再细分，所有目标直接挂在对应一级文件夹下。
set(CMAKE_FOLDER "Lib")
add_subdirectory(lib)

# 公共接口库：InterfaceBase / PageBase / IOInterface / IOAPPInterface 只编译这一份，
# app 与所有插件链接同一个 plugcommon.dll，避免每个 DLL 各有一份元对象与 vtable
set(CMAKE_FOLDER "Common")
add_subdirectory(common/plug)

# 链接公共接口库，并把 plugcommon.dll 拷到目标输出目录
# （exe 与每个插件 DLL 运行时都得能找到它）
# 注意：这里用 plain 签名，和工程内绝大多数 target_link_libraries 写法一致
function(plug_target_link_common target_name)
    target_link_libraries(${target_name} plugcommon)
    add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:plugcommon>
            $<TARGET_FILE_DIR:${target_name}>)
endfunction()

# 添加子目录
set(CMAKE_FOLDER "Plug")
add_subdirectory(plug)

set(CMAKE_FOLDER "Demo")
add_subdirectory(demo)

set(CMAKE_FOLDER "App")
add_subdirectory(app)

#add_custom_target(install_all
#        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target install
#        DEPENDS mdb plug app
#)