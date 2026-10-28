find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(tst_image_display_plugin tst_image_display_plugin.cpp)
target_link_libraries(tst_image_display_plugin
    PRIVATE Qt::Core Qt::Gui Qt::Widgets plugin_host
)
add_dependencies(tst_image_display_plugin image_display)

add_test(
    NAME tst_image_display_plugin
    COMMAND tst_image_display_plugin "$<TARGET_FILE:image_display>"
)
set_tests_properties(tst_image_display_plugin PROPERTIES
    TIMEOUT 10
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
)

add_executable(tst_image_display_stress tst_image_display_stress.cpp)
target_link_libraries(tst_image_display_stress
    PRIVATE Qt::Core Qt::Gui Qt::Widgets plugin_host
)
add_dependencies(tst_image_display_stress image_display)

add_test(
    NAME tst_image_display_stress
    COMMAND tst_image_display_stress "$<TARGET_FILE:image_display>"
)
set_tests_properties(tst_image_display_stress PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
)
