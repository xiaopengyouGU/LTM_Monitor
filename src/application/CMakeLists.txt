# apps/main_app/CMakeLists.txt
project(LTM_Monitor LANGUAGES CXX)

# 添加资源文件
set(APP_RC ${CMAKE_CURRENT_SOURCE_DIR}/app.rc)  #设置程序图标

# 主程序只需一个 main.cpp
add_executable(${PROJECT_NAME} WIN32
    main.cpp
    app_runtime.cpp
    app_runtime.h
    ${APP_RC}
)

set(APP_RUNTIME_LIBS
    main_window
    data_hub
    api
    record_service
)

# 设置图标（仅 Windows）
if(WIN32)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        RC_ICONS "${CMAKE_CURRENT_SOURCE_DIR}/icon.ico"
    )
endif()

# 链接所有需要的 UI 模块和业务模块
target_link_libraries(${PROJECT_NAME}
    PRIVATE
        ${APP_RUNTIME_LIBS}
)

# Controller 插件不参与链接，但属于应用运行包的一部分。
add_dependencies(${PROJECT_NAME}
    zqwl_controller
    cxkj_controller
    pcan_controller
    canable_controller
)

option(APP_BUILD_TESTS "Build application runtime smoke test" OFF)
if(APP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# 确保运行时能找到依赖的动态库（因输出目录统一，无需额外操作）
