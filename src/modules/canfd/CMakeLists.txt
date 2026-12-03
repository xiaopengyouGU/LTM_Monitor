cmake_minimum_required(VERSION 3.19)
project(canfd VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core)

qt_standard_project_setup()

add_library(canfd_api STATIC
    src/canfd_controller.cpp
)
target_include_directories(canfd_api
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/canfd>
)
target_link_libraries(canfd_api PUBLIC Qt::Core)

set(SOURCES
    src/canfd_manager.cpp
    src/canfd_worker.cpp
)

set(HEADERS
    include/canfd.h
    include/canfd_controller.h
    include/canfd_def.h
    include/canfd_manager.h
    include/canfd_manager_private.h
    include/canfd_worker.h
)

add_library(${PROJECT_NAME} SHARED ${SOURCES} ${HEADERS})
target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include/canfd>
)
target_link_libraries(${PROJECT_NAME}
    PUBLIC
        canfd_api
        Qt::Core
)
target_compile_definitions(${PROJECT_NAME} PRIVATE CANFD_LIBRARY)

add_subdirectory(plugins)

option(CANFD_BUILD_TESTS "Build CAN-FD module tests" OFF)
if(CANFD_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
