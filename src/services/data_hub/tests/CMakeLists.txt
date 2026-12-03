set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Test)

add_executable(tst_data_hub_service tst_data_hub_service.cpp)
target_include_directories(tst_data_hub_service PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(tst_data_hub_service
    PRIVATE data_hub protocol canfd Qt6::Test Qt6::Core
)
add_dependencies(tst_data_hub_service zqwl_controller cxkj_controller)

add_test(NAME tst_data_hub_service COMMAND tst_data_hub_service)

set_tests_properties(tst_data_hub_service PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)
