cmake_minimum_required(VERSION 3.16)
project(${VOFA_APP} LANGUAGES CXX)

file(GLOB_RECURSE SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/*.c"

)
add_library(${VOFA_APP} SHARED
        ${SRC_FILES}
        ${CMAKE_SOURCE_DIR}/common/bus/iomsg.h
)

# 公共接口类改由 plugcommon.dll 提供
plug_target_link_common(${VOFA_APP})

target_include_directories(${VOFA_APP}
        PUBLIC
        ${IOAPP_PATH}
        ${IO_PATH}
)

target_link_libraries(${VOFA_APP}
        Qt${QT_VERSION_MAJOR}::Core
        nng
)

install(TARGETS ${VOFA_APP}
        ARCHIVE DESTINATION lib     # 静态库 (.a / .lib)
        LIBRARY DESTINATION lib     # 共享库 (.so / .dll)
        RUNTIME DESTINATION plugins
)

# 编译时生成时间字符串
string(TIMESTAMP BUILD_TIMESTAMP "%Y-%m-%d %H:%M:%S")

# 生成metadata.json，里面增加build_time字段
# 元数据文件名为 selfioapp.json，与 vofaapp.h 中 Q_PLUGIN_METADATA 一致
configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/selfioapp.in.json
        ${CMAKE_CURRENT_SOURCE_DIR}/selfioapp.json
        @ONLY
)
