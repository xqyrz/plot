cmake_minimum_required(VERSION 3.16)
project(${ATCPSERVER_LIB} LANGUAGES CXX)


add_definitions(-DQCUSTOMPLOT_USE_OPENGL)

file(GLOB_RECURSE SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/*.h"

)
add_library(${ATCPSERVER_LIB} SHARED
        ${SRC_FILES}
        ${BUS_PATH}/bus.h
        ${BUS_PATH}/bus.cpp
        ${CMAKE_SOURCE_DIR}/common/bus/iomsg.h
)

# 公共接口类改由 plugcommon.dll 提供
plug_target_link_common(${ATCPSERVER_LIB})

MESSAGE("ATCPSERVER_LIB ${ATCPSERVER_LIB}")
target_include_directories(${ATCPSERVER_LIB}
        PUBLIC
        ${IO_PATH}
        ${IO_PATH}/asio/asio/asio/include
)

target_link_libraries(${ATCPSERVER_LIB}
        Qt${QT_VERSION_MAJOR}::Core
        nng

)
if(WIN32)
    target_link_libraries(${ATCPSERVER_LIB} ws2_32 mswsock)
endif()
install(TARGETS ${ATCPSERVER_LIB}
        ARCHIVE DESTINATION lib     # 静态库 (.a / .lib)
        LIBRARY DESTINATION lib     # 共享库 (.so / .dll)
        RUNTIME DESTINATION plugins
)

# 编译时生成时间字符串
string(TIMESTAMP BUILD_TIMESTAMP "%Y-%m-%d %H:%M:%S")

# 生成metadata.json，里面增加build_time字段
configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.in.json
        ${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.json
        @ONLY
)
