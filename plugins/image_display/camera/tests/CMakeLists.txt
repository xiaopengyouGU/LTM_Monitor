find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Network)

add_executable(tst_camera_smoke tst_camera_smoke.cpp)
target_link_libraries(tst_camera_smoke
    PRIVATE Qt::Core Qt::Gui Qt::Network image_camera_core
)

add_test(NAME tst_camera_smoke COMMAND tst_camera_smoke)
set_tests_properties(tst_camera_smoke PROPERTIES
    TIMEOUT 10
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_camera_stress tst_camera_stress.cpp)
target_link_libraries(tst_camera_stress
    PRIVATE Qt::Core Qt::Gui Qt::Network image_camera_core
)

add_test(NAME tst_camera_stress COMMAND tst_camera_stress)
set_tests_properties(tst_camera_stress PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_camera_reconnect tst_camera_reconnect.cpp)
target_link_libraries(tst_camera_reconnect
    PRIVATE Qt::Core Qt::Gui Qt::Network image_camera_core
)

add_test(NAME tst_camera_reconnect COMMAND tst_camera_reconnect)
set_tests_properties(tst_camera_reconnect PROPERTIES
    TIMEOUT 15
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)

add_executable(tst_mjpeg_parser tst_mjpeg_parser.cpp)
target_link_libraries(tst_mjpeg_parser
    PRIVATE Qt::Core image_camera_core
)

add_test(NAME tst_mjpeg_parser COMMAND tst_mjpeg_parser)
set_tests_properties(tst_mjpeg_parser PROPERTIES
    TIMEOUT 10
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
)
