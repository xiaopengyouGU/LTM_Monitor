cmake_minimum_required(VERSION 3.19)
project(image_display VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Network)

qt_standard_project_setup()
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/widget/ui)

add_library(image_camera_core STATIC
    camera/src/camera_manager.cpp
    camera/src/mjpeg_parser.cpp
    camera/src/camera_worker.cpp
    camera/include/camera.h
    camera/include/camera_def.h
    camera/include/camera_manager.h
    camera/include/camera_manager_private.h
    camera/include/camera_worker.h
    camera/include/mjpeg_parser.h
)

target_include_directories(image_camera_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/camera/include
)

target_link_libraries(image_camera_core
    PUBLIC Qt::Core Qt::Gui Qt::Network
)

target_compile_definitions(image_camera_core PUBLIC CAMERA_STATIC)

add_library(image_camera_widget STATIC
    widget/src/camera_widget.cpp
    widget/include/camera_widget.h
    widget/ui/camera_widget.ui
)

target_include_directories(image_camera_widget
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/widget/include
)

target_link_libraries(image_camera_widget
    PUBLIC Qt::Core Qt::Gui Qt::Widgets image_camera_core
)

target_compile_definitions(
    image_camera_widget PUBLIC CAMERA_WIDGET_STATIC
)

add_library(${PROJECT_NAME} MODULE
    src/image_display_plugin.cpp
    include/image_display_plugin.h
    widget/img.qrc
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
        Qt::Network
        plugin_api
        image_camera_core
        image_camera_widget
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME "image_display"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/plugins"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/plugins"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/plugins"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/plugins"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/plugins"
)

option(IMAGE_DISPLAY_BUILD_TESTS "Build image display plugin contract test" OFF)
if(IMAGE_DISPLAY_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
    add_subdirectory(camera/tests)
    add_subdirectory(widget/tests)
endif()
