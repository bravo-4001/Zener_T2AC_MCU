#ifndef MAIN_H
#define MAIN_H

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "driver/twai.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "mqtt_client.h"
#include "stdlib.h"
#include "nvs.h"
#include "string.h"
#include "esp_mac.h"
#include "host/ble_gatt.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "driver/adc.h"
#include "esp_adc_cal.h"
#include "esp_adc/adc_oneshot.h"
#include <esp_http_client.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include "../components/canLib/canFunction.h"
#include "../components/BLE/bleFunction.h"
#include "../components/Services/services.h"
#include "../components/NVS/FetchNVSdata.h"
#include "../components/NVS/SaveNVSdata.h"
#include "../components/rfidUart/rfidUART.h"
#include "../components/wifi_mgr/wifi_task.h"
#include "../components/wifi_mgr/wifi_globals.h"
#include "../components/wifi_mgr/wifi_storage.h"
#include "../components/TimestampUtils/timestampUtils.h"

#define BATTERY_VOLTAGE_CUTOFF   (float)9.0
#define FIRMWARE_VERSION          "1.0.4"

//GPIO definitions used in the project 
#define EMERGENCY_STOP_PRESS    GPIO_NUM_2
#define INTERNET_LED            GPIO_NUM_21
#define SUPPLY_LED              GPIO_NUM_22
#define CS_GUNB_LED             GPIO_NUM_5
#define FAULT_GUNB_LED          GPIO_NUM_4
#define CS_GUNA_LED             GPIO_NUM_26
#define FAULT_GUNA_LED          GPIO_NUM_25
#define GPIO_BATTERY            GPIO_NUM_18         // Configure as Digital Output 

////UART Variables defintion -- For RFID  
#define EM18_UART_PORT  UART_NUM_1
#define EM18_UART_TXD   -1                   // Not used
#define EM18_UART_RXD   GPIO_NUM_19         // Connect EM-18 TX here
#define BUF_SIZE        128

//UART Variables defintion -- For OCPP Communication
#define OCPP_UART_PORT UART_NUM_2
#define OCPP_UART_TXD  GPIO_NUM_17          //
#define OCPP_UART_RXD  GPIO_NUM_16           // Connect EM-18 TX here

//Timer Macro defined for the Timer task
#define TIMER_RES_HZ     1000000        //The timer counts in microseconds (1 MHz resolution) So i am using 1 tick = 1microsecond resolution
#define TIMER_PERIOD_US  1000           // Alarm every 1000 µs = 1 ms

//Macros Defined for Main Logic Task 
// ---------- logic timing ----------
#define LOGIC_PERIOD_MS     100   // main_task tick (100 ms)

// ---------- fault detection thresholds ----------
#define CP_E_FAULT_MS       1000   // CP=E for 1s -> fault
#define GRID_V_FAULT_MS     60000  // grid voltage abnormal for 60s
#define GRID_I_FAULT_MS     1000   // grid current abnormal for 1s
#define NE_V_FAULT_MS       1000   // neutral-earth abnormal for 1s
#define RCMU_I_FAULT_MS     1000   // RCMU leakage abnormal for 1s
#define CHARGING_CP_A_MS    1000   // CP=A while charging >1s -> fault

// ---------- thresholds (example, can adjust to IEC spec) ----------
#define GRID_VOLTAGE_MIN    180.0f   // volts
#define GRID_VOLTAGE_MAX    280.0f
//#define GRID_CURRENT_MAX  32.0f    //amps
#define NE_VOLTAGE_MAX      10.0f    //volts
#define RCMU_CURRENT_MAX    30.0f    //mA

extern TaskHandle_t can_task_handle;
extern TaskHandle_t main_task_handle;
extern TaskHandle_t wifi_task_handler;
extern TaskHandle_t rfid_task_handle;
extern TaskHandle_t ocpp_task_handle;
extern SemaphoreHandle_t rfid_handle;
extern SemaphoreHandle_t can_handle;

extern uint16_t global_conn_handle;
extern bool wifi_connected;
extern bool wifi_initialised;
extern bool internet_connected;
extern bool temporarywifiInitialisedCalled;
extern uint8_t indicateToBLEScanDone;
extern char connected_ssid[32];
extern char connected_password[32];
extern bool chargingStatusNotifyEnabled;

extern char rfid_tapped_core0[15];
extern char rfid_tapped_IPC[15];
extern uint8_t rfid_swipe_count_core0;
extern uint8_t rfid_swipe_count_ipc;
extern bool rfidTagConfiguration1ON ;
extern bool rfidTagConfiguration2ON ;
extern uint8_t rfidActive;
extern uint8_t rfidActiveIPC;
extern uint8_t rfidActiveCore1;
extern bool resetRFIDSwipeCountCore0 ;
extern bool resetRFIDSwipeCountIPC ;
extern bool resetRFIDSwipeCountCore1 ;
extern bool rfidTag1ReceivedCore0 ;
extern bool rfidTag1ReceivedIPC ;
extern bool rfidTag1ReceivedCore1 ;
extern bool rfidTag0ReceivedCore0 ;
extern bool rfidTag0ReceivedIPC ;
extern bool rfidTag0ReceivedCore1 ;
extern bool decrementRFIDswipecountCore0 ;
extern bool decrementRFIDswipecountIPC ;
extern bool decrementRFIDswipecountCore1 ;

extern uint8_t canStatusCore0;
extern uint8_t canStatusIPC;

//Extern Variables for Unavailability 
extern bool determineChargerMode ; //Default Offline 
extern bool availabilitySetByServer;
extern bool localListPresent ;
extern bool InternetConnectionStatus ;
extern bool webSocketConnectionStatus ;
extern bool ReceivedStopFromBLE;

extern bool auth;
extern bool available;
extern bool fault;
extern char offlinePinFromUser[10];
extern bool offlinePinReceived;

//Boolean Variables for OCPP Controller 
extern bool authorizeConfirmationAcceptedFromOCPPServer ;

//Boolean Variable for Charging Termination 
extern bool localGracefulTerminationByUser ;
extern bool localGracefulTerminationByEV  ;
extern bool remoteStopFromOCPPServer ;

//Value to be written for Reading Time 
extern char dateTimeValue[80];
extern char dateTimeValueIPC[80];
extern char dateTimeValueCore1[80];

extern bool energyReceivedCore1;
extern bool energyReceivedIPC;
extern bool energyReceivedCore0;

extern bool saveEnergyDataCore1;
extern bool saveEnergyDataIPC;
extern bool saveEnergyDataCore0;

extern bool energyDataSavedCore0;

extern char errorCode[9][90];
extern char connectorStatus[7][25];
extern bool resetSentForSyncToOcpp;
extern bool espResetAfterInternetConnectionChanged;

extern float energy_read;
extern float sessionWh;
extern uint8_t testCounterCAN;
extern bool bleInitiated;
extern bool resetReceived ;

extern float batteryVoltageValuefloat;
extern float batteryVoltageAvg;
extern float grid_max_current;

//Enums Definition
typedef uint8_t faultStatusEnum;
enum{
    CLEARED = 1,
    PERSISTANT = 2
};
typedef enum {
    AVAILABLE = 0,
    UNAVAILABLE,
    FAULTED,
    CHARGING,
    FINISHING,
    PREPARING
} connector_status_t;
extern connector_status_t prev_status;
extern connector_status_t new_status;

typedef enum { UNAV_NONE=0, UNAV_SERVER_SET, UNAV_NO_WS_NO_LOCAL } unavail_reason_t;

typedef uint8_t faultDescriptionEnum;
enum{
    NO_FAULT = 0,
    FAULT_GRID_V,
    EMERGENCY_STOP,
    FAULT_CAN,
    FAULT_CP_E,
    FAULT_RCMU_I,
    FAULT_NE_V,
    FAULT_GRID_I,
    //EV DISCONNECT CASE 
    FAULT_EV_DISCONNECT
};
extern faultDescriptionEnum faultReason;

typedef uint8_t cpStateEnum;
enum{
    CP_STATE_A = 0,
    CP_STATE_B,
    CP_STATE_C,
    CP_STATE_D,
    CP_STATE_E,
    CP_STATE_F
};

typedef enum {
    EVSE_STATE_NOT_READY = 1,
    EVSE_STATE_READY     = 2
} evseStateEnum;

typedef uint8_t brandEnum;
enum{
	PYRAMID_ELECTRONICS = 1,
	ELECTROWAVES_ELECTRONICS = 2,
	Ez_PYRAMID = 3,
	VOLTIC = 4,
	CHARGESOL = 5,
	ZENERGIZE = 6	
};

typedef uint8_t powerInputTypeEnum;
enum{
    AC_ = 1,
    DC_ = 2
};

typedef uint8_t communicationStatusEnum;
enum{
    DISCONNECTED = 1,
    CONNECTED = 2
};

typedef uint8_t statusEnum;
enum{
    DISABLED = 1,
    ENABLED = 2
};
extern statusEnum pmuStatusFlag;

typedef uint8_t meterTypeEnum;
enum{
    ACTUAL = 1,
    VIRTUAL = 2
};

typedef uint8_t totalRatedPowerEnum;
enum{
    CHARGER_POWER_3_3_KW = 1,
    CHARGER_POWER_7_4_KW = 2,   
    CHARGER_POWER_11_KW  = 3,    
    CHARGER_POWER_22_KW  = 4      
};

typedef uint8_t chargerModeEnum;
enum{
    OFFLINE = 1,
    ONLINE = 2
};

typedef uint8_t chargingTypeEnum;
enum{
    HOME = 1,
    PUBLIC = 2
};

typedef uint8_t deviceTypeEnum;
enum{
    DC = 1,
    TYPE2AC = 2,
    AC001 = 3,
    GTSI = 4
};

typedef uint8_t connectorTypesEnum;
enum{
    CCS = 1,
    GBT,
    CHAdeMO,
    CHAoJi,
    DC001,
    Type2AC
};

typedef uint8_t noOfPhasesEnum;
enum{
    SINGLE_PHASE_AC = 1,
    THREE_PHASE_AC = 2
};

typedef uint8_t monthEnum;
enum{
    JAN = 1,
    FEB,
    MARCH,
    APRIL,
    MAY,
    JUNE,
    JULY,
    AUGUST,
    SEPTEMBER,
    OCTOBER,
    NOVEMBER,
    DECEMBER
};

typedef uint8_t webSocketTypeEnum;
enum{
    NON_SECURED = 0,
    SECURED
};

typedef uint8_t ocppVersionEnum;
enum{
    OCPP_1_6 = 1,
    OCPP_2_0
};

typedef uint8_t connectorIdEnum;
enum{
    CONNECTORA = 1,
    CONNECTORB = 2
};

typedef uint8_t StopReasonAC;
enum {
    reasonStopButtonBLE = 1,                 // User pressed physical stop button
    reasonEarthFault = 2,                 // Earth leakage or ground fault detected
    reasonSmokeDetected = 3,              // Smoke/fire sensor triggered
    reasonDoorOpen = 4,                   // Cabinet door opened (if applicable)
    reasonGridFailure = 6,                // Grid power lost or unstable
    reasonHardwareTrip = 15,              // Internal hardware protection triggered
    reasonThermalFault = 19,              // Over-temperature detected
    reasonSpuriousFault = 20,             // Unclassified or unexpected fault
    reasonCANAFailed = 21,                // Internal CAN bus A communication failure (optional)
    reasonCANBFailed = 22,                // Internal CAN bus B communication failure (optional)
    reasonEV = 23,                        // EV signaled error or disconnected unexpectedly
    reasonRemoteStop = 26,                 // Charging stopped from mobile application via Remote Stop
    reasonRFID = 27,                      // RFID card used to stop charging
    reasonResetReceivedFromServer = 28,   // Remote stop/reset command via OCPP
    reasonChargingComplete = 30,          // EV requested stop or SOC full
    reasonEMButton = 31,                  // Emergency stop button pressed
    reasonIDTagDeauthorized = 32,         // Authorization revoked during session
    reasonChargingAmountLimit = 33,       // kWh or time limit reached
    unknownError = 34,                    // Catch-all for undefined errors
    tcpConnectionClosed = 102,            // TCP session (e.g., OCPP) closed unexpectedly
    ethLinkDownDetected = 104             // Ethernet cable unplugged or network down
};
extern StopReasonAC stopReason;
// RFID ACTIVE ENUMS Defintion
typedef uint8_t rfidActiveEnum;
enum{
    INACTIVE = 1,
    ACTIVE_WITH_CONFIGURATION_1,
    ACTIVE_WITH_CONFIGURATION_2,
    ACTIVE_WITH_CONNECTOR_STATUS
};

//Enum to be sent in the OCPP Data
typedef uint8_t changeAvalabilityEnum;
enum{
    INOPERATIVE = 0,
    OPERATIVE
};
extern changeAvalabilityEnum changeAvailabiltyFromServer1;
extern changeAvalabilityEnum changeAvailabiltyFromServer2;

// Macro for WiFi Service
#define DISABLE 1
#define ENABLE  2

//Variables Declaration 
typedef struct
{
    bool seq1_received;
    bool seq2_received;
    bool seq3_received;
    bool seq4_received; //Added fro Sequence 4
} LLC_DataStatus_t;
extern LLC_DataStatus_t llcDataStatus;

//Structure for CAN reception
typedef struct
{
    // Sequence 1
    float phaseA_voltage;
    float phaseB_voltage;
    float phaseC_voltage;
    uint8_t temperature;
    uint8_t soc; // Temperature in Celsius

    // Sequence 2
    float phaseA_current;
    float phaseB_current;
    float phaseC_current;
    uint8_t chargingStatus;

    // Sequence 3
    float rcmu;
    float ne_voltage;
    uint8_t cp_state;
    float duty_cycle;
    uint8_t connector_state;
    float instantaneous_power;
    float energyPerMinute;
    
    // Data status flags
    LLC_DataStatus_t llcDataStatus;

}LLC_Data_t;
extern LLC_Data_t Data_Sensed_LLC;
extern LLC_Data_t Data_Sensed_LLC_IPC;
extern LLC_Data_t Data_Sensed_LLC_Core0;

//Structure for First Time configuration from BLE 
typedef struct
{
  deviceTypeEnum deviceType ;
  uint8_t num_connector;
  connectorTypesEnum connector_types[2];
  noOfPhasesEnum noOfPhases;
  uint8_t noOfPCM;
  char totalRatedPowerValue[5];
  char serialNumber[26];
  char time[10];
  char date[10];     
  statusEnum dynamicPowerSharing;
  monthEnum configMonth;
  int configYear;
  uint8_t ftcSettingFlagDone; // Flag to indicate if first-time configuration is done
}firstTimeData_t;
extern firstTimeData_t firstTimeConfigData;
extern firstTimeData_t firstTimeConfigDataIPC;
extern firstTimeData_t firstTimeConfigDataCore1;

//Structure for Security Setting from BLE 
typedef struct {
    char offline_pin[40]; // Pin for offline mode
    statusEnum ftuMode; // FTU mode status
    chargerModeEnum chargerMode; // Charger mode (Offline/Online)
    statusEnum neVoltageFaultEnabled;
    statusEnum rcmuFaultEnabled;
} securityConfig_t;
extern securityConfig_t securitySetting;

typedef struct{
    char url_str[300];
    char host_str[300];
    char port_str[10];
    webSocketTypeEnum ocpp_security; 
    ocppVersionEnum ocpp_version;
    char tariff_str[10];
}connectionConfiguration_t;
extern connectionConfiguration_t connectionConfiguration;

typedef struct{
    uint8_t gun_per_phase_current;
    uint8_t authenticationFlag; 
    uint8_t evse_state;
}connectorConfiguration_t;
extern connectorConfiguration_t connectorConfiguration;
extern connectorConfiguration_t connectorConfigurationIPC;
extern connectorConfiguration_t connectorConfigurationCore1;

typedef struct {
    uint8_t rfidNo;
    char rfid_tag[2][15]; 
    char rfid_tag_nvs[2][15];                
} rfid_struct_t;
extern rfid_struct_t rfid_data;
extern rfid_struct_t rfid_ipc;

typedef struct{
    char gunACurrent[8]; 
    char gunBCurrent[8];
    char gunAPower[8];
    char gunBPower[8];
}limitConfig_t;
extern limitConfig_t limitConfigData;

//Structure for Charging Session 
typedef struct{
    uint8_t connectorId;
    char pinValue[10]; 
    uint8_t stopConnectorId;
}chargingSession_t;
extern chargingSession_t chargingSessionData;

//WiFi Service Structure  
typedef struct {
    uint8_t ssid[70];                     /**< SSID of AP */
} NetworkStruct;
extern NetworkStruct Networks[20];

typedef struct {
    uint8_t LAP : 2;
    uint8_t CAP : 2;
    uint8_t GAP : 2;
    uint8_t SSID_No : 5;
    uint8_t password_length : 7;
    uint8_t password_received[100];
} WiFiServiceStruct;
extern WiFiServiceStruct WifiService;

typedef struct {
    uint8_t NAP_count  : 5;
    uint8_t retry_num : 3;
    uint8_t connection_result : 3;
    uint8_t connection_status : 3;

} WiFiServiceLocalStruct;
extern WiFiServiceLocalStruct WiFiServiceLocal;

extern void initOcppUartAndCreateTask();

#define MCU_COMM_TAG "OCPP_COMM"
#define OCPP_DATA_TAG "OCPP_DATA"

#endif