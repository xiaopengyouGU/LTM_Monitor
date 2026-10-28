find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(tst_image_files tst_image_files.cpp)
target_link_libraries(tst_image_files
    PRIVATE Qt::Core Qt::Gui Qt::Widgets image_camera_widget
)

add_test(NAME tst_image_files COMMAND tst_image_files)
set_tests_properties(tst_image_files PROPERTIES
    TIMEOUT 10
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
)

add_executable(tst_camera_visibility tst_camera_visibility.cpp)
target_link_libraries(tst_camera_visibility
    PRIVATE Qt::Core Qt::Gui Qt::Widgets Qt::Network image_camera_widget
)

add_test(NAME tst_camera_visibility COMMAND tst_camera_visibility)
set_tests_properties(tst_camera_visibility PROPERTIES
    TIMEOUT 15
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
)
