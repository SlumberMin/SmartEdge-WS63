#===============================================================================
# @brief SmartEdge WS63 competition project samples
#===============================================================================

if(DEFINED CONFIG_SMARTEDGE_SUPPORT_GATEWAY)
    add_subdirectory_if_exist(gateway_ui)
endif()

if(DEFINED CONFIG_SMARTEDGE_SUPPORT_LIGHTING_NODE)
    add_subdirectory_if_exist(iiczm)
endif()

if(DEFINED CONFIG_SMARTEDGE_SUPPORT_ENVIRONMENT_NODE)
    add_subdirectory_if_exist(envir)
endif()

if(DEFINED CONFIG_SMARTEDGE_SUPPORT_APPLIANCE_NODE)
    add_subdirectory_if_exist(jdkzjd)
endif()

if(DEFINED CONFIG_SMARTEDGE_SUPPORT_SECURITY_NODE)
    add_subdirectory_if_exist(security)
endif()

set(SOURCES "${SOURCES}" PARENT_SCOPE)
set(PUBLIC_HEADER "${PUBLIC_HEADER}" PARENT_SCOPE)
