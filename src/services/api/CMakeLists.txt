cmake_minimum_required(VERSION 3.19)
project(api VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Network HttpServer)

qt_standard_project_setup()

set(SOURCES
    src/api_manager.cpp
    src/api_worker.cpp
    src/api_worker_control.cpp
)

set(HEADERS
    include/api_manager.h
    src/api_manager_private.h
    src/api_worker.h
    src/api_worker_private.h
)

add_library(${PROJECT_NAME} SHARED ${SOURCES} ${HEADERS})

target_include_directories(${PROJECT_NAME}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/api>
)

target_link_libraries(${PROJECT_NAME}
    PUBLIC
        Qt::Core
        Qt::Network
        Qt::HttpServer
        data_hub_types
)

target_compile_definitions(${PROJECT_NAME} PRIVATE API_LIBRARY)

option(API_BUILD_TESTS "Build ApiManager service tests" OFF)
if(API_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
