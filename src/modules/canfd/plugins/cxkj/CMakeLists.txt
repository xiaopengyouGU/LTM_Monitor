add_library(cxkj_controller MODULE
    src/cxkj_controller.cpp
    include/cxkj_controller.h
    include/cxkj_controller.json
)
target_include_directories(cxkj_controller
    PRIVATE
        include
        lib
)
target_link_libraries(cxkj_controller
    PRIVATE canfd_api Qt::Core
)
set_target_properties(cxkj_controller PROPERTIES
    PREFIX ""
    OUTPUT_NAME "cxkj_controller"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/canfd/plugins/cxkj"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/canfd/plugins/cxkj"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/canfd/plugins/cxkj"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/output/Debug/canfd/plugins/cxkj"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/canfd/plugins/cxkj"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/output/Release/canfd/plugins/cxkj"
)

add_custom_command(TARGET cxkj_controller POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:cxkj_controller>/lib
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/ControlCANFD.dll
        $<TARGET_FILE_DIR:cxkj_controller>/lib/ControlCANFD.dll
    COMMENT "Deploying ControlCANFD.dll with cxkj_controller"
)
