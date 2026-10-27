cmake_minimum_required(VERSION 3.19)
project(plugin_api VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Widgets)

add_library(${PROJECT_NAME} INTERFACE)

target_include_directories(${PROJECT_NAME}
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/plugin_api>
)

target_link_libraries(${PROJECT_NAME} INTERFACE Qt::Core Qt::Widgets)
