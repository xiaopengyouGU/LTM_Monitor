set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Test Widgets)

add_executable(tst_fat_fish_plugin tst_fat_fish_plugin.cpp)
target_link_libraries(tst_fat_fish_plugin
    PRIVATE
        Qt6::Test
        Qt6::Widgets
        plugin_host
)
add_dependencies(tst_fat_fish_plugin fat_fish)

add_test(
    NAME tst_fat_fish_plugin
    COMMAND cmake -E env
            "FAT_FISH_TEST_PLUGIN=$<TARGET_FILE:fat_fish>"
            "$<TARGET_FILE:tst_fat_fish_plugin>"
            -o
            "-,txt"
)
set_tests_properties(tst_fat_fish_plugin PROPERTIES
    TIMEOUT 20
    ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
)

if(TARGET fat_fish_import)
    add_executable(tst_fat_fish_import_plugin tst_fat_fish_import_plugin.cpp)
    target_link_libraries(tst_fat_fish_import_plugin
        PRIVATE
            Qt6::Test
            Qt6::Widgets
            plugin_host
    )
    add_dependencies(tst_fat_fish_import_plugin fat_fish_import)

    add_test(
        NAME tst_fat_fish_import_plugin
        COMMAND cmake -E env
                "FAT_FISH_TEST_PLUGIN=$<TARGET_FILE:fat_fish_import>"
                "$<TARGET_FILE:tst_fat_fish_import_plugin>"
                -o
                "-,txt"
    )
    set_tests_properties(tst_fat_fish_import_plugin PROPERTIES
        TIMEOUT 20
        ENVIRONMENT "${LTM_TEST_ENVIRONMENT};QT_QPA_PLATFORM=offscreen"
    )
endif()
