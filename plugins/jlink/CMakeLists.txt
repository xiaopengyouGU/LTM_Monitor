cmake_minimum_required(VERSION 3.19)
project(jlink VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets)

qt_standard_project_setup()
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/widget/ui)

set(JLINK_RUNTIME_DLL "" CACHE FILEPATH "Path to the bundled JLink_x64.dll")
if(NOT EXISTS "${JLINK_RUNTIME_DLL}")
    if(DEFINED ENV{JLINK_DLL_PATH} AND EXISTS "$ENV{JLINK_DLL_PATH}")
        set(JLINK_RUNTIME_DLL "$ENV{JLINK_DLL_PATH}"
            CACHE FILEPATH "Path to the bundled JLink_x64.dll" FORCE)
    elseif(EXISTS "D:/GoodThing/HPM_SDK_Develop/JLink/JLink_V936/JLink_x64.dll")
        set(JLINK_RUNTIME_DLL
            "D:/GoodThing/HPM_SDK_Develop/JLink/JLink_V936/JLink_x64.dll"
            CACHE FILEPATH "Path to the bundled JLink_x64.dll" FORCE)
    else()
        unset(JLINK_RUNTIME_DLL CACHE)
        find_file(JLINK_RUNTIME_DLL
            NAMES JLink_x64.dll
            HINTS "D:/GoodThing/HPM_SDK_Develop/JLink/JLink_V936"
            NO_DEFAULT_PATH
        )
    endif()
endif()
if(NOT EXISTS "${JLINK_RUNTIME_DLL}")
    message(FATAL_ERROR
        "JLink_x64.dll not found. Set JLINK_RUNTIME_DLL or JLINK_DLL_PATH.")
endif()

add_library(jlink_core STATIC
    core/src/jlink_api.cpp
    core/src/jlink_manager.cpp
    core/src/jlink_worker.cpp
    core/include/jlink_api.h
    core/include/jlink_manager.h
    core/include/jlink_types.h
    core/include/jlink_worker.h
    core/src/jlink_manager_private.h
)

target_include_directories(jlink_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/core/include
)

target_link_libraries(jlink_core PUBLIC Qt::Core)
target_compile_definitions(jlink_core PUBLIC JLINK_CORE_STATIC)

add_library(jlink_widget STATIC
    widget/src/jlink_widget.cpp
    widget/include/jlink_widget.h
    widget/ui/jlink_widget.ui
)

target_include_directories(jlink_widget
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/widget/include
)

target_link_libraries(jlink_widget
    PUBLIC
        Qt::Core
        Qt::Gui
        Qt::Widgets
        jlink_core
)

add_library(${PROJECT_NAME} MODULE
    src/jlink_plugin.cpp
    include/jlink_plugin.h
    widget/jlink.qrc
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
        jlink_core
        jlink_widget
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME "jlink"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/plugins"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/plugins"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/plugins"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/plugins"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/plugins"
)

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${JLINK_RUNTIME_DLL}"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/JLink_x64.dll"
    COMMENT "Deploying JLink_x64.dll with the J-Link plugin"
)

install(FILES "${JLINK_RUNTIME_DLL}" DESTINATION bin/plugins)

option(JLINK_BUILD_TESTS "Build J-Link plugin tests" OFF)
if(JLINK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
