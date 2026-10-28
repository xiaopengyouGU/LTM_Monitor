cmake_minimum_required(VERSION 3.19)
project(chart_workspace VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

set(SOURCES
    src/chart_workspace.cpp
)

set(HEADERS
    include/i_chart_workspace.h
    include/chart_workspace.h
)

add_library(${PROJECT_NAME} SHARED ${SOURCES} ${HEADERS})

target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/chart_workspace>
)

target_link_libraries(${PROJECT_NAME}
    PUBLIC
        Qt::Core
        Qt::Widgets
        chart
        chart_dialog
        data_hub_api
)

target_compile_definitions(${PROJECT_NAME} PRIVATE CHART_WORKSPACE_LIBRARY)
