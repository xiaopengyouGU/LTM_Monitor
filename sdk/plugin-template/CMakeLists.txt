cmake_minimum_required(VERSION 3.19)
project(ltm_demo_plugin VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets)

if(NOT LTM_SDK_ROOT)
    set(LTM_SDK_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." CACHE PATH "LTM_Monitor SDK root")
endif()
list(PREPEND CMAKE_PREFIX_PATH "${LTM_SDK_ROOT}/lib/cmake")
find_package(LTMPluginSDK 0.5 CONFIG REQUIRED)

qt_standard_project_setup()

add_library(${PROJECT_NAME} MODULE
    include/ltm_demo_plugin.h
    src/ltm_demo_plugin.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(${PROJECT_NAME} PRIVATE LTM::PluginAPI)

set_target_properties(${PROJECT_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME "ltm_demo_plugin"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/plugins"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins"
)
