add_test(
    NAME tst_main_window_dependencies
    COMMAND ${CMAKE_COMMAND}
        -DMAIN_WINDOW_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/../src/mainwindow.cpp
        -DMAIN_WINDOW_HEADER=${CMAKE_CURRENT_SOURCE_DIR}/../include/mainwindow.h
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_dependencies.cmake
)
