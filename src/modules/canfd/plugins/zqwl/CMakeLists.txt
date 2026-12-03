add_library(zqwl_controller MODULE
    src/zqwl_controller.cpp
    include/zqwl_controller.h
    include/zqwl_controller.json
)
target_include_directories(zqwl_controller
    PRIVATE
        include
        lib
)
target_link_libraries(zqwl_controller
    PRIVATE canfd_api Qt::Core
)
set_target_properties(zqwl_controller PROPERTIES
    PREFIX ""
    OUTPUT_NAME "zqwl_controller"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/canfd/plugins/zqwl"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/canfd/plugins/zqwl"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/canfd/plugins/zqwl"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/canfd/plugins/zqwl"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/canfd/plugins/zqwl"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/canfd/plugins/zqwl"
)

add_custom_command(TARGET zqwl_controller POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:zqwl_controller>/lib
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/zlgcan.dll
        $<TARGET_FILE_DIR:zqwl_controller>/lib/zlgcan.dll
    COMMENT "Deploying zlgcan.dll with zqwl_controller"
)
