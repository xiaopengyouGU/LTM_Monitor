add_library(canable_controller MODULE
    src/canable_controller.cpp
    src/canable_timestamp.h
    include/canable_controller.h
    include/canable_controller.json
)
target_include_directories(canable_controller
    PRIVATE include
)
target_link_libraries(canable_controller
    PRIVATE canfd_api Qt::Core
)
set_target_properties(canable_controller PROPERTIES
    PREFIX ""
    OUTPUT_NAME "canable_controller"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/canfd/plugins/canable"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/canfd/plugins/canable"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/canfd/plugins/canable"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/canfd/plugins/canable"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/canfd/plugins/canable"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/canfd/plugins/canable"
)

add_custom_command(TARGET canable_controller POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:canable_controller>/lib
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libusb-1.0.dll
        $<TARGET_FILE_DIR:canable_controller>/lib/libusb-1.0.dll
    COMMENT "Deploying libusb-1.0.dll with canable_controller"
)
