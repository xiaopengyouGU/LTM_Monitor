add_library(pcan_controller MODULE
    src/pcan_controller.cpp
    include/pcan_controller.h
    include/pcan_controller.json
)
target_include_directories(pcan_controller
    PRIVATE
        include
        lib
)
target_link_libraries(pcan_controller
    PRIVATE canfd_api Qt::Core
)
set_target_properties(pcan_controller PROPERTIES
    PREFIX ""
    OUTPUT_NAME "pcan_controller"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/canfd/plugins/pcan"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/canfd/plugins/pcan"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/canfd/plugins/pcan"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/canfd/plugins/pcan"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/canfd/plugins/pcan"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/canfd/plugins/pcan"
)

add_custom_command(TARGET pcan_controller POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:pcan_controller>/lib
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/PCANBasic.dll
        $<TARGET_FILE_DIR:pcan_controller>/lib/PCANBasic.dll
    COMMENT "Deploying PCANBasic.dll with pcan_controller"
)
