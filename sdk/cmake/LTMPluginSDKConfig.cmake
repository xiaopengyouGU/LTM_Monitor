include(CMakeFindDependencyMacro)
find_dependency(Qt6 6.5 COMPONENTS Core Gui Widgets)

get_filename_component(LTM_SDK_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

if(NOT TARGET LTM::PluginAPI)
    add_library(LTM::PluginAPI INTERFACE IMPORTED)
    set_target_properties(LTM::PluginAPI PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${LTM_SDK_ROOT}/include/plugin"
        INTERFACE_LINK_LIBRARIES "Qt6::Core;Qt6::Gui;Qt6::Widgets"
    )
endif()
