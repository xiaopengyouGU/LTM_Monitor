find_package(Qt6 6.2 REQUIRED COMPONENTS Core Widgets)

add_executable(tst_chart_dialog_config tst_chart_dialog_config.cpp)
target_link_libraries(tst_chart_dialog_config
    PRIVATE Qt::Core Qt::Widgets chart_dialog chart
)

add_test(NAME tst_chart_dialog_config COMMAND tst_chart_dialog_config)
set_tests_properties(tst_chart_dialog_config PROPERTIES
    TIMEOUT 10
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
)
