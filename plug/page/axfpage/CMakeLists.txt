cmake_minimum_required(VERSION 3.16)
project(axfpage VERSION 0.1 LANGUAGES CXX)

add_library(${PROJECT_NAME} SHARED
        ${CMAKE_SOURCE_DIR}/common/bus/iomsg.h
        axftree.h
        axftree.cpp
        axfmodel.h
        axfmodel.cpp
        axfpage.h
        axfpage.cpp
        Axfui.cpp
        Axfui.h
        Axfui.ui

)

# 公共接口类改由 plugcommon.dll 提供
plug_target_link_common(${PROJECT_NAME})

target_include_directories(${PROJECT_NAME}
        PUBLIC
        ${IO_PATH}
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(${PROJECT_NAME}
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Widgets
        dwarfapp::dwarfapp
        binfile::binfile
        nng
)
#if(WIN32)
#    target_link_libraries(${JLINKARM} ws2_32 mswsock)
#endif()
install(TARGETS ${PROJECT_NAME}
        ARCHIVE DESTINATION lib     # 静态库 (.a / .lib)
        LIBRARY DESTINATION lib     # 共享库 (.so / .dll)
        RUNTIME DESTINATION plugins
)


add_executable(${PROJECT_NAME}test
        axftree.h
        axftree.cpp
        axfmodel.h
        axfmodel.cpp
        axfpage.h
        axfpage.cpp
        Axfui.cpp
        Axfui.h
        Axfui.ui
        main.cpp
)
target_link_libraries(${PROJECT_NAME}test
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Widgets
        dwarfapp::dwarfapp
        binfile::binfile
        nng
)
plug_target_link_common(${PROJECT_NAME}test)
install(TARGETS ${PROJECT_NAME}test
        ARCHIVE DESTINATION bin     # 静态库 (.a / .lib)
        LIBRARY DESTINATION bin     # 共享库 (.so / .dll)
        RUNTIME DESTINATION bin
)

# 编译时生成时间字符串
string(TIMESTAMP BUILD_TIMESTAMP "%Y-%m-%d %H:%M:%S")

# 生成metadata.json，里面增加build_time字段
configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.in.json
        ${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.json
        @ONLY
)
