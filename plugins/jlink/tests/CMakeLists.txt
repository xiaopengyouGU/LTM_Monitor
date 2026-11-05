set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Test Widgets)

add_executable(tst_jlink_plugin tst_jlink_plugin.cpp)
target_link_libraries(tst_jlink_plugin
    PRIVATE
        Qt6::Test
        Qt6::Widgets
        plugin_host
)
add_dependencies(tst_jlink_plugin jlink)

add_test(
    NAME tst_jlink_plugin
    COMMAND cmake -E env
            "JLINK_TEST_PLUGIN=$<TARGET_FILE:jlink>"
            "$<TARGET_FILE:tst_jlink_plugin>"
            -o
            "-,txt"
)
set_tests_properties(tst_jlink_plugin PROPERTIES
    TIMEOUT 20
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
)

option(JLINK_HARDWARE_TESTS "Run tests against the locally connected J-Link" OFF)
if(JLINK_HARDWARE_TESTS)
    add_executable(tst_jlink_hardware tst_jlink_hardware.cpp)
    target_link_libraries(tst_jlink_hardware PRIVATE Qt6::Test jlink_core)
    add_dependencies(tst_jlink_hardware jlink)

    if(EXISTS "${JLINK_RUNTIME_DLL}")
        add_test(
            NAME tst_jlink_hardware
            COMMAND "$<TARGET_FILE:tst_jlink_hardware>"
                    -o
                    "-,txt"
        )
        set_tests_properties(tst_jlink_hardware PROPERTIES
            TIMEOUT 30
            ENVIRONMENT "${LTM_TEST_ENVIRONMENT}"
        )
    endif()
endif()
