set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Test Widgets)

add_executable(tst_app_runtime
    tst_app_runtime.cpp
    ../app_runtime.cpp
    ../app_runtime.h
)

target_include_directories(tst_app_runtime PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(tst_app_runtime PRIVATE
    ${APP_RUNTIME_LIBS}
    Qt6::Test
    Qt6::Network
)

add_test(NAME tst_app_runtime COMMAND tst_app_runtime)
set_tests_properties(tst_app_runtime PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
)

add_test(
    NAME tst_architecture_boundaries
    COMMAND ${CMAKE_COMMAND}
            -DLTM_SOURCE_DIR=${CMAKE_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_architecture.cmake
)
