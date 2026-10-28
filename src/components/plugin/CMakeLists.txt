cmake_minimum_required(VERSION 3.19)
project(plugin VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

add_library(plugin_api INTERFACE)

target_include_directories(plugin_api
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/plugin>
)

target_link_libraries(plugin_api INTERFACE Qt::Core Qt::Widgets)

set(SOURCES
    src/plugin_host.cpp
)

set(HEADERS
    include/plugin_host.h
)

add_library(plugin_host SHARED ${SOURCES} ${HEADERS})

target_include_directories(plugin_host
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/plugin>
)

target_link_libraries(plugin_host
    PUBLIC Qt::Core Qt::Widgets plugin_api
)

target_compile_definitions(plugin_host PRIVATE PLUGIN_HOST_LIBRARY)
