cmake_minimum_required(VERSION 3.19)
project(record_service VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core)

qt_standard_project_setup()

add_library(${PROJECT_NAME} SHARED
    include/record_entry.h
    include/record_log.h
    include/record_service.h
    src/record_service.cpp
)

target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/record>
)

target_link_libraries(${PROJECT_NAME}
    PUBLIC
        Qt::Core
    PRIVATE
        record
)

target_compile_definitions(${PROJECT_NAME} PRIVATE RECORD_SERVICE_LIBRARY)
