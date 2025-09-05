idf_component_register(
    SRCS "main.c" "../components/canLib/canFunction.c" "../components/BLE/bleFunction.c" "../components/NVS/FetchNVSdata.c" "../components/NVS/SaveNVSdata.c" "../components/Services/services.c"  "../components/rfidUart/rfidUart.c"
    "../components/wifi_mgr/wifi_globals.c" "../components/wifi_mgr/wifi_ping.c" "../components/wifi_mgr/wifi_state.c" "../components/wifi_mgr/wifi_storage.c" "../components/wifi_mgr/wifi_task.c" # required, # list the source files of this component
    "../components/ocppUartComm/uartFunctions.c"
    "../components/ocppUartComm/ocppUartRx/reqMsgHandler.c"
    "../components/ocppUartComm/ocppUartRx/dataMsgHandler.c"
    "../components/ocppUartComm/ocppUartRx/confMsgHandler.c"
    "../components/ocppUartComm/ocppUartTx.c"
    "../components/TimestampUtils/timestampUtils.c"   
    INCLUDE_DIRS        # optional, add here public include directories
    PRIV_INCLUDE_DIRS   # optional, add here private include directories
    REQUIRES
    PRIV_REQUIRES       # optional, list the private requirements
)
