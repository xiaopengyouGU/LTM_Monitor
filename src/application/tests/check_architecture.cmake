if(NOT DEFINED LTM_SOURCE_DIR)
    message(FATAL_ERROR "LTM_SOURCE_DIR is required")
endif()

set(_roots
    "${LTM_SOURCE_DIR}/src/application"
    "${LTM_SOURCE_DIR}/src/ui_widgets"
)

set(_forbidden_tokens
    "SerialManager"
    "CanfdManager"
    "EthernetManager"
    "RecordManager"
    "#include \"serial.h\""
    "#include \"canfd.h\""
    "#include \"ethernet.h\""
    "#include \"record.h\""
    "#include \"record_manager.h\""
)

foreach(_root IN LISTS _roots)
    file(GLOB_RECURSE _sources
        LIST_DIRECTORIES false
        "${_root}/*.cpp"
        "${_root}/*.h"
    )
    foreach(_file IN LISTS _sources)
        if(_file MATCHES "/tests/")
            continue()
        endif()
        file(READ "${_file}" _content)
        foreach(_token IN LISTS _forbidden_tokens)
            string(FIND "${_content}" "${_token}" _position)
            if(NOT _position EQUAL -1)
                message(FATAL_ERROR
                    "Architecture boundary violation (${_token}): ${_file}")
            endif()
        endforeach()
    endforeach()
endforeach()

message(STATUS "Architecture boundaries verified")
