cmake_minimum_required(VERSION 3.19)
project(LTM_Project VERSION 0.5.4 LANGUAGES CXX)

#使用Qt自带的gcc编译器，否则可能出现版本不一致导致的奇怪问题：
#如：Debug模式下，程序不运行，但是Release模式下程序正常运行
#需要将Qt的dll库文件添加到环境变量PATH中，否则不能运行output文件夹中的.exe文件
#执行一次即可，例如：
#set PATH=D:\Qt\6.5.11\mingw_64\bin;%PATH%，借助python脚本script.py可以自动完成
# 设置运行时输出目录为构建目录下的output
# 顶层 CMakeLists.txt

# 设置 C++ 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 启用 Qt 自动工具
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# 查找 Qt 组件
# 先补一个本机 Qt 提示，使 IDE 的 CMake 解析也能找到 Qt6
if(NOT DEFINED CMAKE_PREFIX_PATH AND DEFINED ENV{QTDIR})
    list(APPEND CMAKE_PREFIX_PATH "$ENV{QTDIR}")
endif()
if(NOT DEFINED Qt6_DIR)
    foreach(_qt_hint "D:/Qt/6.5.11/mingw_64")
        if(EXISTS "${_qt_hint}/lib/cmake/Qt6/Qt6Config.cmake")
            list(APPEND CMAKE_PREFIX_PATH "${_qt_hint}")
        endif()
    endforeach()
endif()
find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Sql SerialPort Network)

# CTest 统一运行环境：测试不再依赖调用者当前终端的 PATH。
get_target_property(LTM_QT_CORE_LOCATION Qt6::Core IMPORTED_LOCATION)
get_filename_component(LTM_QT_BIN_DIR "${LTM_QT_CORE_LOCATION}" DIRECTORY)
get_filename_component(LTM_QT_PREFIX_DIR "${LTM_QT_BIN_DIR}" DIRECTORY)
set(LTM_TEST_ENVIRONMENT
    "PATH=${LTM_QT_BIN_DIR}"
    "QT_PLUGIN_PATH=${LTM_QT_PREFIX_DIR}/plugins"
)

# 启用 CTest：chart 模块自带压力测试（src/modules/chart/tests），
# 构建后可用 ctest --test-dir build -R tst_chart --output-on-failure 运行
include(CTest)

# 统一输出目录（所有目标输出到 build/output/ 下）
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/output)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/output)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/output)

# 多配置支持（Debug/Release）
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR}/output/Debug)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR}/output/Release)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR}/output/Debug)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR}/output/Release)

# 按顺序添加模块子目录
add_subdirectory(src/modules)
add_subdirectory(src/components)
add_subdirectory(src/services)
add_subdirectory(src/ui_widgets)
add_subdirectory(plugins)
add_subdirectory(src/application)

include(GNUInstallDirs)
# TARGET为可执行文件名
#执行cmake --install build, 将可执行文件（.exe）和相关的依赖安装到默认的安装目录下
#一般为C:/Program File(x86)/xx， 这时双击可执行文件（.exe）可以直接运行，无需配置环境变量

# ========== 统一安装 ==========
# 1. 安装主程序（假设 application 中定义了 UIM_APP 目标）
set(APP_NAME LTM_Monitor)       #可执行文件名
install(TARGETS ${APP_NAME}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE DESTINATION .
)

# 2. 安装所有动态库模块（手动列出目标）
set(MODULE_TARGETS
    chart
    serial
    canfd
    ethernet
    record
    protocol
    data_map
    chart_map
    uds_server
    status_bar
    data_hub
    api
    record_service
    chart_workspace
    plugin_host
    chart_dialog
    log_analysis
    main_window
    canfd_widget
    map_table
    uds_widget
    # 如果有其他模块，继续添加
)

foreach(target ${MODULE_TARGETS})
    install(TARGETS ${target}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        #INCLUDES DESTINATION include， 注释该行，避免与手动安装冲突
    )
endforeach()

install(TARGETS image_display
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
)
install(TARGETS jlink
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
)
install(TARGETS fat_fish
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
)
install(TARGETS dynamo
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins
)
install(TARGETS zqwl_controller
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/zqwl
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/zqwl
)
install(TARGETS cxkj_controller
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/cxkj
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/cxkj
)
install(TARGETS pcan_controller
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/pcan
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/pcan
)
install(TARGETS canable_controller
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/canable
    LIBRARY DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/canable
)

# 3. 安装每个模块的头文件（直接平铺到 include/ 下，模块间需保证文件名唯一）
install(DIRECTORY src/modules/chart/include/ DESTINATION include/chart)
install(DIRECTORY src/modules/serial/include/ DESTINATION include/serial)
install(DIRECTORY src/modules/canfd/include/ DESTINATION include/canfd)
install(FILES src/modules/canfd/README.md DESTINATION include/canfd)
install(DIRECTORY src/modules/ethernet/include/ DESTINATION include/ethernet)
install(DIRECTORY src/modules/record/include/ DESTINATION include/record)
install(DIRECTORY src/components/data_map/include/ DESTINATION include/data_map)
install(DIRECTORY src/components/protocol/include/ DESTINATION include/protocol)
install(DIRECTORY src/components/chart_map/include/ DESTINATION include/chart_map)
install(DIRECTORY src/components/uds_server/include/ DESTINATION include/uds_server)
install(DIRECTORY src/ui_widgets/status_bar/include/ DESTINATION include/status_bar)
install(FILES
    src/services/data_hub/include/data_hub.h
    src/services/data_hub/include/data_hub_types.h
    DESTINATION include/data_hub
)
install(DIRECTORY src/services/api/include/ DESTINATION include/api)
install(DIRECTORY src/services/record/include/ DESTINATION include/record)
install(DIRECTORY src/ui_widgets/chart_workspace/include/ DESTINATION include/chart_workspace)
install(DIRECTORY src/components/plugin/include/ DESTINATION include/plugin)
install(DIRECTORY src/ui_widgets/log_analysis/include/ DESTINATION include/log_analysis)
install(DIRECTORY src/ui_widgets/uds_widget/include/ DESTINATION include/uds_widget)
install(DIRECTORY src/ui_widgets/main_window/include/ DESTINATION include/main_window)
install(DIRECTORY src/ui_widgets/chart_dialog/include/ DESTINATION include/chart_dialog)
install(DIRECTORY src/ui_widgets/canfd_widget/include/ DESTINATION include/canfd_widget)
install(DIRECTORY src/ui_widgets/map_table/include/ DESTINATION include/map_table)
# 如果有其他模块，继续添加

# 插件 SDK：最小模板、CMake 包、构建脚本与 Agent 说明
install(DIRECTORY sdk/plugin-template DESTINATION .)
install(DIRECTORY sdk/cmake/ DESTINATION lib/cmake/LTMPluginSDK)
install(DIRECTORY sdk/tools/ DESTINATION tools)
install(FILES
    sdk/sdk-info.json
    sdk/README.md
    documents/LTM-Agent.skills
    DESTINATION .
)

# 4. 安装第三方库
# 安装 SQLite 驱动插件文件夹到可执行文件所在目录
set(SQLDRIVERS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lib/sqldrivers)
if(EXISTS ${SQLDRIVERS_DIR})
    install(DIRECTORY ${SQLDRIVERS_DIR}
        DESTINATION ${CMAKE_INSTALL_BINDIR}
        USE_SOURCE_PERMISSIONS
        FILES_MATCHING PATTERN "*.dll"
    )
endif()

# chart 运行时依赖 qcustomplot.dll；CAN-FD 厂商 DLL 随各自 Controller 插件包部署。
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/chart/third_party/QCustomPlot/qcustomplot.dll
    DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/canfd/plugins/zqwl/lib/zlgcan.dll
    DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/zqwl/lib
)
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/canfd/plugins/cxkj/lib/ControlCANFD.dll
    DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/cxkj/lib
)
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/canfd/plugins/pcan/lib/PCANBasic.dll
    DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/pcan/lib
)
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/canfd/plugins/canable/lib/libusb-1.0.dll
    DESTINATION ${CMAKE_INSTALL_BINDIR}/canfd/plugins/canable/lib
)
# 如果有其他第三方 DLL，同理

# 5. 生成 Qt 部署脚本（将 Qt 运行时依赖复制到安装目录）
qt_generate_deploy_app_script(
    TARGET ${APP_NAME}
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
