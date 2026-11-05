cmake_minimum_required(VERSION 3.19)
project(data_hub VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core)

qt_standard_project_setup()

set(SOURCES
    src/data_hub.cpp
    src/data_hub_worker.cpp
    src/data_hub_worker.h
)

set(HEADERS
    include/data_hub.h
)

add_library(data_hub_types INTERFACE)
target_include_directories(data_hub_types
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(data_hub_types INTERFACE Qt::Core chart)

add_library(${PROJECT_NAME} SHARED ${SOURCES} ${HEADERS})

target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/data_hub>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(${PROJECT_NAME}
    PUBLIC
        data_hub_types
    PRIVATE
        serial
        canfd
        ethernet
        protocol
)

target_compile_definitions(${PROJECT_NAME} PRIVATE DATA_HUB_LIBRARY)

option(DATA_HUB_BUILD_TESTS "Build DataHub service contract tests" OFF)
if(DATA_HUB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
