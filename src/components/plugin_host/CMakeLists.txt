cmake_minimum_required(VERSION 3.19)
project(plugin_host VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

set(SOURCES
    src/plugin_host.cpp
)

set(HEADERS
    include/plugin_host.h
)

add_library(${PROJECT_NAME} SHARED ${SOURCES} ${HEADERS})

target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/plugin_host>
)

target_link_libraries(${PROJECT_NAME}
    PUBLIC Qt::Core Qt::Widgets plugin_api
)

target_compile_definitions(${PROJECT_NAME} PRIVATE PLUGIN_HOST_LIBRARY)
