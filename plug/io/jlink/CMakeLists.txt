cmake_minimum_required(VERSION 3.16)
project(${JLINKARM})

file(GLOB_RECURSE SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
)
file(GLOB_RECURSE HEAD_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
)
add_library(${JLINKARM} SHARED
        ${SRC_FILES}
        ${HEAD_FILES}
        ${BUS_PATH}/bus.h
        ${BUS_PATH}/bus.cpp
        ${CMAKE_SOURCE_DIR}/common/bus/iomsg.h
)

# 公共接口类改由 plugcommon.dll 提供
plug_target_link_common(${JLINKARM})

target_include_directories(${JLINKARM}
        PUBLIC
        ${IO_PATH}
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(${JLINKARM}
        Qt${QT_VERSION_MAJOR}::Core
        binfile::binfile
        nng
)

install(TARGETS ${JLINKARM}
        ARCHIVE DESTINATION lib     # 静态库 (.a / .lib)
        LIBRARY DESTINATION lib     # 共享库 (.so / .dll)
        RUNTIME DESTINATION plugins
)

install(FILES ${HEAD_FILES}
        DESTINATION include/${JLINKARM}
)

# 编译时生成时间字符串
string(TIMESTAMP BUILD_TIMESTAMP "%Y-%m-%d %H:%M:%S")

# 生成metadata.json，里面增加build_time字段
configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.in.json
        ${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.json
        @ONLY
)
