find_package(Qt6 6.2 REQUIRED COMPONENTS Test)

add_executable(tst_dynamo_protocol tst_dynamo_protocol.cpp)
target_link_libraries(tst_dynamo_protocol
    PRIVATE Qt::Core Qt::Test dynamo_core
)

add_test(NAME tst_dynamo_protocol COMMAND tst_dynamo_protocol)
set_tests_properties(tst_dynamo_protocol PROPERTIES
    TIMEOUT 10
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_dynamo_manager tst_dynamo_manager.cpp)
target_link_libraries(tst_dynamo_manager
    PRIVATE Qt::Core Qt::Test dynamo_core
)

add_test(NAME tst_dynamo_manager COMMAND tst_dynamo_manager)
set_tests_properties(tst_dynamo_manager PROPERTIES
    TIMEOUT 10
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_dynamo_plugin tst_dynamo_plugin.cpp)
target_link_libraries(tst_dynamo_plugin
    PRIVATE Qt::Core Qt::Gui Qt::Widgets Qt::Test plugin_host
)
add_dependencies(tst_dynamo_plugin dynamo)

add_test(NAME tst_dynamo_plugin COMMAND tst_dynamo_plugin)
set_tests_properties(tst_dynamo_plugin PROPERTIES
    TIMEOUT 15
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)
