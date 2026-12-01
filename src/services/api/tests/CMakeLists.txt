set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Test Network HttpServer)

add_executable(tst_api_manager tst_api_manager.cpp)
target_link_libraries(tst_api_manager
    PRIVATE api Qt6::Test Qt6::Network Qt6::HttpServer
)

add_test(NAME tst_api_manager COMMAND tst_api_manager)
set_tests_properties(tst_api_manager PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_api_pipeline tst_api_pipeline.cpp)
target_include_directories(tst_api_pipeline PRIVATE
    ${CMAKE_SOURCE_DIR}/src/services/data_hub/src
)
target_link_libraries(tst_api_pipeline
    PRIVATE
        api
        data_hub
        canfd
        protocol
        Qt6::Test
        Qt6::Network
        Qt6::HttpServer
)

add_test(NAME tst_api_pipeline COMMAND tst_api_pipeline)
set_tests_properties(tst_api_pipeline PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_api_stress tst_api_stress.cpp)
target_link_libraries(tst_api_stress
    PRIVATE
        api
        Qt6::Test
        Qt6::Network
        Qt6::HttpServer
)

add_test(NAME tst_api_stress COMMAND tst_api_stress)
set_tests_properties(tst_api_stress PROPERTIES
    TIMEOUT 60
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_api_channel_write tst_api_channel_write.cpp)
target_link_libraries(tst_api_channel_write
    PRIVATE
        api
        data_hub
        Qt6::Test
        Qt6::Network
        Qt6::HttpServer
)

add_test(NAME tst_api_channel_write COMMAND tst_api_channel_write)
set_tests_properties(tst_api_channel_write PROPERTIES
    TIMEOUT 15
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_api_transport_control tst_api_transport_control.cpp)
target_link_libraries(tst_api_transport_control
    PRIVATE
        api
        Qt6::Test
        Qt6::Network
        Qt6::HttpServer
)

add_test(NAME tst_api_transport_control COMMAND tst_api_transport_control)
set_tests_properties(tst_api_transport_control PROPERTIES
    TIMEOUT 20
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)
