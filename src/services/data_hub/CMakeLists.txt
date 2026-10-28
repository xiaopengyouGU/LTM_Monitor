cmake_minimum_required(VERSION 3.19)
project(data_hub VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core)

qt_standard_project_setup()

set(SOURCES
    src/data_hub.cpp
)

set(HEADERS
    include/data_hub.h
)

add_library(data_hub_api SHARED
    src/i_data_hub_service.cpp
    include/api/i_data_hub_service.h
)

target_include_directories(data_hub_api
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/api>
        $<INSTALL_INTERFACE:include/${PROJECT_NAME}>
)

target_link_libraries(data_hub_api PUBLIC Qt::Core chart)
target_compile_definitions(data_hub_api PRIVATE DATA_HUB_LIBRARY)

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
        data_hub_api
        serial
        canfd
        ethernet
        protocol
        data_map
        chart_map
)

target_compile_definitions(${PROJECT_NAME} PRIVATE DATA_HUB_LIBRARY)

option(DATA_HUB_BUILD_TESTS "Build DataHub service contract tests" OFF)
if(DATA_HUB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
