cmake_minimum_required(VERSION 3.19)
project(dynamo VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets SerialPort)

qt_standard_project_setup()
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/src/ui)

add_library(dynamo_core STATIC
    src/dynamo.cpp
    src/dynamo_protocol.cpp
    include/dynamo.h
    include/dynamo_protocol.h
)

target_include_directories(dynamo_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(dynamo_core
    PUBLIC
        Qt::Core
        Qt::SerialPort
        protocol
)

target_compile_definitions(dynamo_core PUBLIC DYNAMO_CORE_STATIC)

add_library(${PROJECT_NAME} MODULE
    include/dynamo_plugin.h
    include/dynamo_widget.h
    src/dynamo_plugin.cpp
    src/dynamo_widget.cpp
    src/ui/dynamo_widget.ui
    images/dynamo.qrc
)

target_include_directories(${PROJECT_NAME}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        Qt::Core
        Qt::Gui
        Qt::Widgets
        plugin_api
        dynamo_core
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME "dynamo"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/plugins"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/plugins"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/plugins"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/plugins"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/plugins"
)

option(DYNAMO_BUILD_TESTS "Build dynamo plugin tests" OFF)
if(DYNAMO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
