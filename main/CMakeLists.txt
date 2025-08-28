idf_component_register(
    SRCS "main.c" "../components/canLib/canFunction.c" "../components/BLE/bleFunction.c" "../components/NVS/FetchNVSdata.c" "../components/NVS/SaveNVSdata.c" "../components/Services/services.c"  "../components/rfidUart/rfidUart.c"
    "../components/wifi_mgr/wifi_globals.c" "../components/wifi_mgr/wifi_ping.c" "../components/wifi_mgr/wifi_state.c" "../components/wifi_mgr/wifi_storage.c" "../components/wifi_mgr/wifi_task.c" # required, # list the source files of this component
    INCLUDE_DIRS        # optional, add here public include directories
    PRIV_INCLUDE_DIRS   # optional, add here private include directories
    REQUIRES
    PRIV_REQUIRES       # optional, list the private requirements
)
