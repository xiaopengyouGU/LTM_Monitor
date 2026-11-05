cmake_minimum_required(VERSION 3.19)
project(fat_fish VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets)

qt_standard_project_setup()

add_library(${PROJECT_NAME} MODULE
    src/fat_fish_plugin.cpp
    include/fat_fish_plugin.h
    widget/src/fat_fish_widget.cpp
    widget/include/fat_fish_widget.h
    widget/fat_fish.qrc
)

target_include_directories(${PROJECT_NAME}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/widget/include
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        Qt::Core
        Qt::Gui
        Qt::Widgets
        plugin_api
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME "fat_fish"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/plugins"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/plugins"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/plugins"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/plugins"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/plugins"
)

option(FAT_FISH_BUILD_TESTS "Build fat fish plugin contract test" OFF)
option(FAT_FISH_BUILD_IMPORT_SAMPLE
       "Build a larger fat fish plugin for import testing" ON)

if(FAT_FISH_BUILD_IMPORT_SAMPLE)
    add_library(fat_fish_import MODULE
        src/fat_fish_plugin.cpp
        include/fat_fish_plugin.h
        widget/src/fat_fish_widget.cpp
        widget/include/fat_fish_widget.h
        widget/fat_fish.qrc
    )
    target_include_directories(fat_fish_import
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/include
            ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/widget/include
    )
    target_link_libraries(fat_fish_import
        PRIVATE
            Qt::Core
            Qt::Gui
            Qt::Widgets
            plugin_api
    )
    target_compile_definitions(fat_fish_import
        PRIVATE
            FAT_FISH_LARGE_VARIANT
            "FAT_FISH_PLUGIN_ID=\"ltm.fat-fish-large\""
    )
    set_target_properties(fat_fish_import PROPERTIES
        PREFIX ""
        OUTPUT_NAME "fat_fish_large"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugin_import_test"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugin_import_test"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/plugin_import_test"
        LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/plugin_import_test"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugin_import_test"
        LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugin_import_test"
    )
endif()

if(FAT_FISH_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
