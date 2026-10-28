file(READ "${MAIN_WINDOW_SOURCE}" SOURCE_CONTENT)
file(READ "${MAIN_WINDOW_HEADER}" HEADER_CONTENT)
set(CONTENT "${SOURCE_CONTENT}\n${HEADER_CONTENT}")

set(FORBIDDEN_INCLUDES
    "data_hub.h"
    "serial.h"
    "serial_manager.h"
    "canfd.h"
    "canfd_manager.h"
    "ethernet.h"
    "ethernet_manager.h"
    "record.h"
    "record_manager.h"
    "chart.h"
    "chart_manager.h"
    "ltm_protocol.h"
    "data_map.h"
    "chart_map.h"
    "uds_server.h"
    "plugin_host.h"
)

foreach(ITEM ${FORBIDDEN_INCLUDES})
    string(FIND "${CONTENT}" "#include \"${ITEM}\"" FOUND)
    if(NOT FOUND EQUAL -1)
        message(FATAL_ERROR "MainWindow 不得直接包含具体实现头文件: ${ITEM}")
    endif()
endforeach()

set(FORBIDDEN_CREATIONS
    "new SerialManager"
    "new CanfdManager"
    "new EthernetManager"
    "new RecordManager"
    "new ChartManager"
    "new DataHub"
    "new ModbusMaster"
    "new PluginHost"
)

foreach(ITEM ${FORBIDDEN_CREATIONS})
    string(FIND "${CONTENT}" "${ITEM}" FOUND)
    if(NOT FOUND EQUAL -1)
        message(FATAL_ERROR "MainWindow 不得直接创建具体实现对象: ${ITEM}")
    endif()
endforeach()
