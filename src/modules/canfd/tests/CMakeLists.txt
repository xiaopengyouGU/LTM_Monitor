find_package(Qt6 6.2 REQUIRED COMPONENTS Test)

add_executable(tst_canfd_controller_plugins tst_canfd_controller_plugins.cpp)
target_link_libraries(tst_canfd_controller_plugins
    PRIVATE canfd Qt6::Test Qt6::Core
)
target_include_directories(tst_canfd_controller_plugins
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/canable/src
)

add_dependencies(tst_canfd_controller_plugins
    zqwl_controller
    cxkj_controller
    pcan_controller
    canable_controller
)

add_test(NAME tst_canfd_controller_plugins
         COMMAND tst_canfd_controller_plugins)
set_tests_properties(tst_canfd_controller_plugins PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)
