/*
    Author - Dhruv Joshi
    Date - 2024-01-01
    Description - This code initializes a GPTimer to toggle a GPIO pin every 1 ms.
                 It also creates a CAN task that runs on core 1, which can be used for CAN communication.

    Also this code is based on the ESP-IDF framework and uses FreeRTOS for task management and creatinon of 
    timer tasks.
*/

#include "main.h"
#include "esp_log.h"
#include "esp_timer.h"
#define NOT_FAULTY(status)  ((status) != FAULTED)

TaskHandle_t can_task_handle = NULL; // Will store handle of CAN task
TaskHandle_t main_task_handle = NULL;// Will store handle of main task which is for intelligence 
TaskHandle_t timer_task_1_handler = NULL;
TaskHandle_t wifi_task_handler = NULL;
TaskHandle_t rfid_task_handle = NULL;
TaskHandle_t ocpp_task_handle = NULL;

SemaphoreHandle_t rfid_handle;
SemaphoreHandle_t can_handle;

connector_status_t status = AVAILABLE;

uint16_t global_conn_handle = BLE_HS_CONN_HANDLE_NONE;
bool wifi_initialised = false;
bool wifi_connected = false;    
bool internet_connected = false;
uint8_t isr_counter =0;
bool chargingStatusNotifyEnabled = false;

//Global Variables to Store the SSID and Password
char connected_ssid[32] = "ssid";     // Max SSID length is 32 + 1 for null
char connected_password[32] = "password"; // Max password length is 64 + 1 for null
bool temporarywifiInitialisedCalled = true;
uint8_t indicateToBLEScanDone = 0;
uint8_t indicateStopToBLE = 0;
uint8_t notifyBLEstartOffline = 0;

//Flags to access the Authentication 
uint8_t rfid_swipe_count_core0;
uint8_t testCounterCAN = 0; //Test Counter 

//++++++++ Declaration Of Variables for CAN Communication ++++++++++
LLC_Data_t Data_Sensed_LLC;  //This takes data from LLC and Stores it in this structure
LLC_Data_t Data_Sensed_LLC_IPC; //This takes data from LLC and Stores it in this structure for IPC Communication
LLC_Data_t Data_Sensed_LLC_Core0; //This takes data from LLC and Stores it in this structure for Core 1 IPC Communication

//++++++++++++++++++++++++++++++++++++++++++++++
uint8_t rfid_swipe_count_ipc;
bool rfidTagConfiguration1ON = false;
bool rfidTagConfiguration2ON = false;
uint8_t rfidActive;
uint8_t rfidActiveIPC ;
uint8_t rfidActiveCore1 ;
//Variable to Fix RFID Issues 
bool resetRFIDSwipeCountCore0 = false;
bool resetRFIDSwipeCountIPC = false;
bool resetRFIDSwipeCountCore1 = false;
//Variable for RFID Tag Reception 
bool rfidTag1ReceivedCore0 = false;
bool rfidTag1ReceivedIPC = false;
bool rfidTag1ReceivedCore1 = false;

bool rfidTag0ReceivedCore0 = false;
bool rfidTag0ReceivedIPC = false;
bool rfidTag0ReceivedCore1 = false;
char authenticatedRFIDtag[15];

bool decrementRFIDswipecountCore0 = false;
bool decrementRFIDswipecountIPC = false;
bool decrementRFIDswipecountCore1 = false;
//++++++++++++++++++++++++++++++++++++++++++++++++++++

uint8_t canStatusCore0;
uint8_t canStatusIPC;

bool e_stopped_press = false;  //Need for detection of Emergency Stop 
float grid_max_current;

//Variables for Unavailability  
bool determineChargerMode = false; //Default Offline 
bool availabilitySetByServer = true;
bool localListPresent = false;
bool InternetConnectionStatus = false;
bool webSocketConnectionStatus = false;

bool auth = false;
bool available = false;
bool fault = false;

//Boolean Flag to perform FINISHING Status 
bool fiveSecPassInFinishState = false;
bool fiveSecPassInPreparingState = false;
bool enteredFinishingFirstTime = false;

//BLE Offline Pin -- from User 
char offlinePinFromUser[10];
bool offlinePinReceived = false;

//Boolean Variables for OCPP Controller 
bool authorizeConfirmationAcceptedFromOCPPServer = false;
bool resetSentForSyncToOcpp = false;
bool espResetAfterInternetConnectionChanged = false;

//Variable for changeAvailability
changeAvalabilityEnum changeAvailabiltyFromServer1 = OPERATIVE;
changeAvalabilityEnum changeAvailabiltyFromServer2 = OPERATIVE;

//Boolean Variable for Charging Termination 
bool localGracefulTerminationByUser = false;
bool localGracefulTerminationByEV  = false;
bool remoteStopFromOCPPServer = false;

//Boolean Variable for BLE Stop 
bool ReceivedStopFromBLE = false;

//Variable to read energy  
float energy_read;
float sessionWh;
bool energyReceivedCore1 = false;
bool energyReceivedIPC = false;
bool energyReceivedCore0 = false;

bool saveEnergyDataCore1 = false;
bool saveEnergyDataIPC= false;
bool saveEnergyDataCore0 = false;
bool energyDataSavedCore0 = false;
bool bleInitiated = false;

//Variable to Read Time from SNTP Server 
char dateTimeValue[80];
char dateTimeValueIPC[80];
char dateTimeValueCore1[80];

static int gridOutCounter = 0;   // counts how long grid has been out of range
bool levelGPIO = false;


//Global Variable to have status value in OCPP
//connector_status_t globalConnectorStatus;
connector_status_t prev_status = UNAVAILABLE;
connector_status_t new_status = UNAVAILABLE;
faultDescriptionEnum faultReason = NO_FAULT;
unavail_reason_t unavailReason = UNAV_NONE;
StopReasonAC stopReason;

//Battery Voltage Calibration Settings 
static esp_adc_cal_characteristics_t adc1_chars;
int batteryVoltageValueInt;
float batteryVoltageValuefloat = 0.0f;
float batteryVoltageAvg = 0.0f;
float batteryVoltageSum = 0.0f;
static bool gridOut15Min = false;
bool resetReceived = false;

//PMU Status Flag 
statusEnum pmuStatusFlag = DISABLED;

//We have initialized the structure with some Dummy Values
firstTimeData_t firstTimeConfigData = {
    .deviceType = TYPE2AC,
    .num_connector = 1,
    .connector_types = {6},  
    .noOfPhases = SINGLE_PHASE_AC,
    .noOfPCM = 0,
    .dynamicPowerSharing = DISABLED,
    .ftcSettingFlagDone = 0,
    .serialNumber = "ZT-Ph1T2AC"
};
firstTimeData_t firstTimeConfigDataIPC;
firstTimeData_t firstTimeConfigDataCore1;

securityConfig_t securitySetting = {
    .chargerMode = OFFLINE,
    .ftuMode = ENABLED,
    .offline_pin = "486486",
    .neVoltageFaultEnabled = ENABLED,
    .rcmuFaultEnabled = ENABLED
};

connectionConfiguration_t connectionConfiguration = {
    .url_str = "192.168.***.***",
    .host_str = "ocpp.zenergize.data.com",
    .port_str = "300",
    .ocpp_security = 0,
    .ocpp_version = 1
};

connectorConfiguration_t connectorConfiguration = {
    .evse_state = 0,
    .gun_per_phase_current = 0,
    .authenticationFlag = 1
};

connectorConfiguration_t connectorConfigurationIPC;
connectorConfiguration_t connectorConfigurationCore1;

WiFiServiceStruct WifiService ={
    .LAP = DISABLE,
    .CAP = DISABLE,
    .GAP = DISABLE,
    .SSID_No = 0,
    .password_length = 0,
    .password_received = {},
};

rfid_struct_t rfid_data = {
    .rfid_tag[0] = "",
    .rfid_tag[1] = ""
}; // For Core 0

rfid_struct_t rfid_ipc ={
    .rfid_tag[0] = "",
    .rfid_tag[1] = ""
}; // For IPC 

limitConfig_t limitConfigData = {
    .gunACurrent = "1000",
    .gunBCurrent = "1000",
    .gunAPower = "1000000",
    .gunBPower = "1000000"
};

chargingSession_t chargingSessionData;

char errorCode[8][90] = {"NoError,NoError", "OtherError,GridUnavailable", "OtherError,EmergencyStopPressed",
                          "OtherError,EV-EVSEModemCommunicationFailure", "OtherError,EVCommunicationError",
                          "OtherError,RCMUFault","OtherError,NEVoltageHigh", "OtherError,OverCurrent"};

char connectorStatus[7][25] = {"Available", "Unavailable", "Faulted", "Charging", "Finishing", "Preparing"};

//------------------------------- Declare Functions - START --------------------------------------- 
bool determine_fault(const LLC_Data_t *s, uint8_t noOfPhases, uint8_t statusCan, connector_status_t c, faultDescriptionEnum *reason);
bool determine_unavailability(bool availabilitySetByServer,   // 1 = available, 0 = unavailable
                              bool isOnlineMode,              // true = online, false = offline
                              bool localListPresent,          // 1 = present, 0 = absent
                              bool internetConnected,         // (can be extended later)
                              bool websocketConnected,        // 1 = connected, 0 = not connected
                              unavail_reason_t *reason);
bool determine_authentication_status();
connector_status_t compute_connector_status(const LLC_Data_t *s,
                                            bool auth,
                                            bool unavailable,
                                            bool fault,
                                            connector_status_t prev);

void config_rfid_system(const char *rfidTag, int swipeCount);
rfidActiveEnum getSystemActiveState(bool value1, bool value2,connector_status_t status);
uint8_t get_current_from_power(noOfPhasesEnum phase, const char *rated_power);
static uint8_t calculate_min_gun_current_offline(void);
static uint8_t calculate_min_gun_current_online(void);
bool charger_mode_determination(chargerModeEnum value);
void compute_LED_status(connector_status_t conStatus, const LLC_Data_t *s);
void charging_session_info_ble();
void ADCInit();
bool should_charge_battery(float batteryVoltage, LLC_Data_t s);
//------------------------------- Declare Functions - END --------------------------------------- 

// --------------- Static Inline Functions to Check certain conditions-START --------------------
static inline bool is_grid_voltage_out_of_range(float v) {
    return (v < GRID_VOLTAGE_MIN || v > GRID_VOLTAGE_MAX);
}

static inline bool is_grid_current_out_of_range(float i) {
    return (i > grid_max_current);
}

static inline bool is_ne_voltage_out_of_range(float v) {
    return (v > NE_VOLTAGE_MAX);
}

static inline bool is_ne_voltage_in_range(float v) {
    return (v <= NE_VOLTAGE_MAX);
}

static inline bool is_rcmu_current_out_of_range(float i) {
    return (i > RCMU_CURRENT_MAX);
}

static inline bool is_rcmu_current_in_range(float i) {
    return (i <= RCMU_CURRENT_MAX);
}

static inline bool is_evse_ready(const LLC_Data_t *data)
{
    bool valid_voltage =
        !is_grid_voltage_out_of_range(data->phaseA_voltage) ||
        !is_grid_voltage_out_of_range(data->phaseB_voltage) ||
        !is_grid_voltage_out_of_range(data->phaseC_voltage);

    bool valid_ne   = !is_ne_voltage_out_of_range(data->ne_voltage);
    bool valid_rcmu = !is_rcmu_current_out_of_range(data->rcmu);

    return (valid_voltage && valid_ne && valid_rcmu);
}

static inline bool is_grid_voltage_in_range(float v) {
     return (v >= GRID_VOLTAGE_MIN && v <= GRID_VOLTAGE_MAX);
}

static inline bool is_grid_current_in_range(float i) {
    return (i <= grid_max_current);
}

static inline bool can_start_charging(bool fault,
                                      bool auth,
                                      bool avail,
                                      connector_status_t prev_status,
                                      const LLC_Data_t *llc_data)
{
    if (!fault &&
        avail &&
        auth &&
        ((prev_status == PREPARING && (llc_data->phaseA_current >= 2.0f || llc_data->phaseB_current >= 2.0f || llc_data->phaseC_current >= 2.0f))
        || prev_status == CHARGING))

    {
        return true;   // ✅ all conditions satisfied
    }
    else
    {
        return false;  // ❌ at least one condition failed
    }
}

static inline bool can_become_available(bool auth,
                                        bool fault,
                                        bool avail,
                                        const LLC_Data_t *llc_data,
                                        connector_status_t prev, uint8_t ftuMode, uint8_t chargerMode)
{
    if ((!auth || (auth && ftuMode == ENABLED && chargerMode == OFFLINE)) 
        && !fault &&
        avail &&
        (llc_data->cp_state == CP_STATE_A || llc_data->cp_state == CP_STATE_F) && (prev != CHARGING) && enteredFinishingFirstTime == false)
    {
        return true;   
    }
    else
    {
        return false;  
    }
}

static inline bool can_become_preparing(bool auth,
                                        bool fault,
                                        bool avail,
                                        const LLC_Data_t *llc_data,
                                        connector_status_t prev)
{
    if (!fault &&
        avail &&
        (auth || llc_data->cp_state == CP_STATE_B || llc_data->cp_state == CP_STATE_C || llc_data->cp_state == CP_STATE_D) &&
        ((prev == AVAILABLE || prev == PREPARING)) && 
        ((llc_data->phaseA_current < 2.0f &&
         llc_data->phaseB_current < 2.0f &&
         llc_data->phaseC_current < 2.0f) || 
        (securitySetting.chargerMode == ONLINE && ocpp_data.startTransactionValueSentToOCPP == false)))
    {
        return true;   // ✅ all conditions satisfied → PREPARING
    }
    else
    {
        return false;  // ❌
    }
}


static inline bool can_become_finishing(bool fault,
                                        bool auth,
                                        bool avail,
                                        connector_status_t prev)
{
    if((((fault || !avail || !auth) && (fiveSecPassInFinishState == false || Data_Sensed_LLC_Core0.cp_state == CP_STATE_B || Data_Sensed_LLC_Core0.cp_state == CP_STATE_C || Data_Sensed_LLC_Core0.cp_state == CP_STATE_D )) 
        || (fiveSecPassInFinishState == false && enteredFinishingFirstTime == true))  
        && (prev == CHARGING || prev == FINISHING))
    {
        return true;
    }
    else 
    {
        return false;
    }
}

//--------------- Static Inline Functions to Check certain conditions-END -----------------------

// Convert string current value to float with 1 decimal place
float string_to_current(const char *current_str) {
    float value = 0.0f;
    sscanf(current_str, "%f", &value);          //read float from string
    return roundf(value * 10.0f) / 10.0f;       //keep 1 decimal place
}

/**
 * @brief GPTimer callback (ISR context)
 * 
 * This function runs every 1 ms.
 * - Toggles a GPIO (1 ms high, 1 ms low → 2 ms period)
 * - Notifies CAN task (runs on core 0)
 */
static bool IRAM_ATTR core_timer_callback(gptimer_handle_t timer, 
                                     const gptimer_alarm_event_data_t *edata, 
                                     void *user_ctx)
{
    static bool level = false;
    static uint32_t counter100ms = 0;  

    // Notify CAN task (ISR-safe API)
    vTaskNotifyGiveFromISR(can_task_handle, NULL);

    // Count up to 100 ms
    counter100ms++;
    if (counter100ms >= 100) {
        counter100ms = 0;
        // Notify another task (ISR-safe API)
        vTaskNotifyGiveFromISR(main_task_handle, NULL);
        //Notify 
        vTaskNotifyGiveFromISR(rfid_task_handle, NULL);
    }

    return true; // Keep the alarm running (auto-reload)
}

/**
 * @brief Main task
 * 
 * Waits for notifications from the ISR every 100ms on core 0
 * Here, you can write your main logic 
 */
static void main_task(void *arg)
{
    uint8_t countSec = 0;
    int countPrep = 0;
    int counterOcpp = 0;
    int counterNotify = 0;
    uint8_t counterBatt = 0;
    uint8_t OnesecCounter = 0;
    uint8_t statusNotificationCounter = 0;
    // static int gridOutCounter = 0;   // counts how long grid has been out of range
    // bool levelGPIO = false;
    //ADC Initialization inside main Task and then waiting in the while (1)
    ADCInit();

    while (1) 
    {
        // Block until ISR sends notification
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        //Grid Out Condition 
        if(firstTimeConfigData.noOfPhases == SINGLE_PHASE_AC)
        {
            if(is_grid_voltage_out_of_range(Data_Sensed_LLC_Core0.phaseA_voltage)) {
                gridOutCounter++;
                if(gridOutCounter >= 9000) 
                {                                   // 15 minutes continuous out of range
                    gridOut15Min = true;
                    gridOutCounter = 0;        // reset after event
                }
            } 
            else {
                gridOutCounter = 0;   // reset if grid is back in range
                gridOut15Min = false;
            }
        }
        else if(firstTimeConfigData.noOfPhases == THREE_PHASE_AC) 
        {
            // --- Three phase (all must be out of range) ---
            if(is_grid_voltage_out_of_range(Data_Sensed_LLC_Core0.phaseA_voltage) &&
            is_grid_voltage_out_of_range(Data_Sensed_LLC_Core0.phaseB_voltage) &&
            is_grid_voltage_out_of_range(Data_Sensed_LLC_Core0.phaseC_voltage)) 
            {
                gridOutCounter++;
                if(gridOutCounter >= 9000) {
                    gridOut15Min = true;
                    gridOutCounter = 0;
                }
            }else 
            {
                gridOutCounter = 0;
                gridOut15Min = false;
            }
        }

        //---------------- Battery Voltage Calculation - START --------------------
        batteryVoltageValueInt = adc1_get_raw(ADC1_CHANNEL_7);
        //ESP_LOGI("Main","The Value of Raw value at ADC is : %d",batteryVoltageValueInt);
        batteryVoltageValuefloat = (0.02)*(float)esp_adc_cal_raw_to_voltage((uint32_t)batteryVoltageValueInt, &adc1_chars);    //Return in mV
        //ESP_LOGI("Main","The Value of Float value at ADC is : %.2f",batteryVoltageValuefloat);
        //---------------- Battery Voltage Calculation - END ------------------------

        //Mutex to take data from RFID into the main task
        if(xSemaphoreTake(rfid_handle, pdMS_TO_TICKS(0)) == pdTRUE) 
        {
            // ---- Critical Section ----
           memcpy(rfid_data.rfid_tag[0], rfid_ipc.rfid_tag[0], sizeof(rfid_data.rfid_tag[0]));
           if (rfid_data.rfid_tag[0][0] != 0x00) {
                // First byte is NOT 0x00
                // if(securitySetting.chargerMode == ONLINE)
                //     memcpy(authenticatedRFIDtag,rfid_data.rfid_tag[0],sizeof(rfid_data.rfid_tag[0]));
                    
                rfidTag0ReceivedCore0 = true;
            }
            else {
                rfidTag0ReceivedCore0 = false;
            }

            memcpy(rfid_data.rfid_tag[1], rfid_ipc.rfid_tag[1], sizeof(rfid_data.rfid_tag[1]));
            if (rfid_data.rfid_tag[1][0] != 0x00) {
                // First byte is NOT 0x00
                rfidTag1ReceivedCore0 = true;
            }
            else {
                rfidTag1ReceivedCore0 = false;
            }

            rfid_swipe_count_core0 = rfid_swipe_count_ipc;
            rfidActiveIPC = rfidActive;
            resetRFIDSwipeCountIPC = resetRFIDSwipeCountCore0;

            rfidTag0ReceivedIPC = rfidTag0ReceivedCore0;
            rfidTag1ReceivedIPC = rfidTag1ReceivedCore0;
            decrementRFIDswipecountIPC = decrementRFIDswipecountCore0;

            // ---- End Critical Section ----
            xSemaphoreGive(rfid_handle);
        }else {
           ESP_LOGE("MUTEX", "Timeout: Couldn't take mutex for IPC copy Inside RFID handle Core0");
        }

        //Mutex to take data from CAN into the main
        if(xSemaphoreTake(can_handle, pdMS_TO_TICKS(0)) == pdTRUE) {
            // ---- Critical Section ----
            memcpy(&Data_Sensed_LLC_Core0, &Data_Sensed_LLC_IPC, sizeof(Data_Sensed_LLC_IPC));
            memcpy(&connectorConfigurationIPC, &connectorConfiguration, sizeof(connectorConfigurationIPC));
            //Variables to exchange data required for CAN Transmission 
            firstTimeConfigDataIPC.noOfPhases = firstTimeConfigData.noOfPhases;     //Input Type
            connectorConfigurationIPC.authenticationFlag = auth;        //Authoriztion 
            connectorConfigurationIPC.gun_per_phase_current = connectorConfiguration.gun_per_phase_current; //Gun per phase current
            connectorConfigurationIPC.evse_state = connectorConfiguration.evse_state; 
            // --------- CAN Status 
            canStatusCore0 = canStatusIPC;
            saveEnergyDataCore0 = saveEnergyDataIPC;
            energyReceivedIPC = energyDataSavedCore0;
            // ---- End Critical Section ----
            xSemaphoreGive(can_handle);
        }else {
           ESP_LOGE("MUTEX", "Timeout: Couldn't take mutex for IPC copy Inside CAN handle core0");
        }
      
        OnesecCounter++;
        if(OnesecCounter >= 10) // Every 1 seconds
        {
            batteryVoltageAvg = batteryVoltageSum/OnesecCounter;
            OnesecCounter = 0;
            batteryVoltageSum = 0;
            //Logic Function for GPIO Battery Control 
           // ESP_LOGI("Main","Average Value %0.2f",batteryVoltageAvg);
            levelGPIO = should_charge_battery(batteryVoltageAvg,Data_Sensed_LLC_Core0);
           // ESP_LOGI("Main","Level of GPIO %d",levelGPIO);
            gpio_set_level(GPIO_BATTERY,levelGPIO);
        }
        else{
           batteryVoltageSum =  batteryVoltageSum + batteryVoltageValuefloat;
        }

        if(resetSentForSyncToOcpp == false)
        {
            data.reset = FORM_MSG;
        }

        if(espResetAfterInternetConnectionChanged == true && (new_status == AVAILABLE || new_status == UNAVAILABLE))
        {
            esp_restart();
        }

        //ESP_LOGI("Main", "\033[0;34mRfid Swipe Count value at CORE 0 %d\033[0m", rfid_swipe_count_core0);
        //ESP_LOGI("Main", "\033[0;34mIn CORE 0 RFID Tag set to: %s\033[0m", rfid_data.rfid_tag[0]);
        // ESP_LOGI("Main","The value of energyDataSavedCore0 %d",energyDataSavedCore0);
        // ESP_LOGI("Main","The value of saveEnergyDataCore0 %d",saveEnergyDataCore0);

        if(saveEnergyDataCore0 == true && energyDataSavedCore0 == false){
           ESP_LOGW("Main","The value of energyPerMinute %.2f",Data_Sensed_LLC_Core0.energyPerMinute);
            if(new_status == CHARGING){
            sessionWh += Data_Sensed_LLC_Core0.energyPerMinute;
            load_session_energy_from_nvs(&energy_read);
            energy_read += Data_Sensed_LLC_Core0.energyPerMinute;
            ESP_LOGI("Main","The value of sessionWh %.2f",sessionWh);
            save_session_energy_to_nvs(energy_read);
            }
            energyDataSavedCore0 = true;
            // --------------------- Monitoring if connector is in CHARGING state ----------------
        }
        if(saveEnergyDataIPC == false)  
            energyDataSavedCore0 = false;

        //++++++++++ Reset the Swipe Count at Core 0 in Main Task +++++++++++++
        if(rfid_swipe_count_ipc == 0){
            resetRFIDSwipeCountCore0 = false;
        }
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

        //Getting the rfid Active Status for the Configuration of RFID Number
        rfidActive = getSystemActiveState(rfidTagConfiguration1ON, rfidTagConfiguration2ON,new_status);
        //ESP_LOGI("Main","the value of rfidActive in main %u",rfidActive);
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        
        // RFID Logic - For Configuration
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++  
        if(rfidTagConfiguration1ON && strcmp(rfid_data.rfid_tag[0],"") != 0 && rfid_swipe_count_core0 == 1)
        {
            //ESP_LOGW("Main","The value in Local Core 0 RFID is %s",rfid_data.rfid_tag[0]);
            //ESP_LOGW("Main","The value in Local Core 0 Swipe Count is %d",rfid_swipe_count_core0);
            config_rfid_system(rfid_data.rfid_tag[0],1);

            uint8_t saved = save_rfid_to_nvs(0); 
            if (saved) {
                    ESP_LOGI("APP", "RFID[0] save success");
                } else {
                    ESP_LOGE("APP", "RFID[0] save failed");
                }
            strcpy(rfid_data.rfid_tag[0], "");
            rfidTagConfiguration1ON = false;
        }
        else if(rfidTagConfiguration2ON && strcmp(rfid_data.rfid_tag[1],"") != 0 && rfid_swipe_count_core0 == 1)
        {
            //ESP_LOGW("Main","The value in Local Core 0 RFID 2 is %s",rfid_data.rfid_tag[1]);
            //ESP_LOGW("Main","The value in Local Core 0 Swipe Count 2 is %d",rfid_swipe_count_core0);
            config_rfid_system(rfid_data.rfid_tag[1],2);

            uint8_t saved = save_rfid_to_nvs(1);   // ✅ save only index 1
                if (saved) {
                    ESP_LOGI("APP", "RFID 2 save success");
                } else {
                    ESP_LOGE("APP", "RFID 2 save failed");
                }
            strcpy(rfid_data.rfid_tag[1], "");
            rfid_swipe_count_core0 = 0;
            rfidTagConfiguration2ON = false;
        }
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

        // If Fault == true --> Fault Exist 
        // If Fault == false --> Fault Doesn't Exist
        fault = determine_fault(&Data_Sensed_LLC_Core0, firstTimeConfigData.noOfPhases, canStatusCore0, new_status, &faultReason);
   
        // If determineChargerMode == true --> Online Mode 
        // If determineChargerMode == false --> Offline 
        determineChargerMode = charger_mode_determination(securitySetting.chargerMode);
      

        // If available == true --> Available  
        // If available == false --> Unavailable 
        available = determine_unavailability(availabilitySetByServer,determineChargerMode,
                                            ocpp_data.localListpresent,ocpp_data.ocppInternetConnected,
                                            ocpp_data.ocppWebsocketConnected,&unavailReason);
        
        // If auth == true --> Authenticated   
        // If auth == false --> Not Authenticated 
        auth = determine_authentication_status();
      

        //Calculate the Status of Connector 
        new_status = compute_connector_status(&Data_Sensed_LLC_Core0,
                                              auth, available, fault,
                                              prev_status);

        ESP_LOGI("Main","New Status is %d",new_status);
        //ESP_LOGI("Main","RFID swipe Count at Core 0 is %d",rfid_swipe_count_core0);

        //ESP_LOGW("Main","Data_StatusNotification %d",data.statusNotification_1); 
        if ((new_status != prev_status) && (data.statusNotification_1 == 0 || data.statusNotification_1 == TX_MSG)){
            //Trigger Status Notification for OCPP Controller
            if(securitySetting.chargerMode == ONLINE){
                ESP_LOGI("Main","\x1b[36mEntered into Form Message in main\x1b[0m");
                ESP_LOGI("Main","\x1b[36mChange from Prev Status %d != New Status %d\x1b[0m",prev_status,new_status); 
                data.statusNotification_1 = FORM_MSG;
            }
            prev_status = new_status;
        }

        //---------------- Code to initiate Online Charging via RFID - START -----------------
        if(securitySetting.chargerMode == ONLINE && (new_status == AVAILABLE || new_status == PREPARING) 
            && (rfid_swipe_count_core0 == 1) && strcmp(rfid_data.rfid_tag[0],"") != 0)
        {
            ESP_LOGI("Main", "\033[0;34mEntered the RFID Authentication Online case\033[0m");
            memcpy(ocpp_data.onlineIdTag,rfid_data.rfid_tag[0],sizeof(rfid_data.rfid_tag[0]));
            ESP_LOGI("Main","The value of OCPP RFID Tag initiated with is %s",ocpp_data.onlineIdTag);
            data.authorize = FORM_MSG;
        }
         //---------------- Code to initiate Online Charging via RFID - END -----------------

        //------------------- Monitoring if connector is in FINISHING state ------------------- 
        if(new_status == FINISHING){
            if((enteredFinishingFirstTime == false) && (fiveSecPassInFinishState == false))
                enteredFinishingFirstTime = true;
            if(countSec < 50)
                countSec++;
            else if(countSec == 50){
                fiveSecPassInFinishState = true;
                ESP_LOGI("Main","5 seconds passed in finishing & enteredFinishingFirstTime set to false");
                enteredFinishingFirstTime = false;
                localGracefulTerminationByUser = false;
                countSec = 0;
            }
            ocpp_data.remoteStartStatusFromOCPPServerConn1 = false;
            ocpp_data.authorizedOCPPServerConn1 = false;
            ocpp_data.remoteStopStatusFromOCPPServerConn1 = false;
            ocpp_data.startTransactionValueSentToOCPP = false;
            decrementRFIDswipecountCore0 = false;
            resetRFIDSwipeCountCore0 = true;
            if(rfidTag0ReceivedCore0 == false)
                rfidTag0ReceivedCore0 = true;
            if(rfidTag1ReceivedCore0 == false)
                rfidTag1ReceivedCore0 = true;
        }
        else {
            //ESP_LOGI("Main","enteredFinishingFirstTime set to false in else");
            enteredFinishingFirstTime = false;
            fiveSecPassInFinishState = false;
        }
        // -------------------------------------------------------------------------------------

        //---------------------- Need to do computation for Preparing State ----------------------
        if(new_status == PREPARING){
            //ESP_LOGI("Main","Value of countPrep %d",countPrep);
            if(countPrep<3000)
                countPrep++;
            else if(countPrep==3000){
                fiveSecPassInPreparingState = true;
                ocpp_data.remoteStartStatusFromOCPPServerConn1 = false;
                ocpp_data.authorizedOCPPServerConn1 = false;
                rfid_swipe_count_core0 = 0;
                resetRFIDSwipeCountCore0 = true;
                countPrep = 0;
            }
            sessionWh = 0.0;
            //ESP_LOGI("Preparing","Made Session Log hours 0.0");
        }
        else{
            fiveSecPassInPreparingState = false;
            countPrep = 0;
        }
        //-------------------------------------------------------------------------

        if(rfid_swipe_count_core0 == 1)
            decrementRFIDswipecountCore0 = false;

        //Determine the EVSE State on basis of Connector State
        if((new_status == UNAVAILABLE || new_status == FAULTED))
            connectorConfiguration.evse_state = 1; //Not Ready 
        else
            connectorConfiguration.evse_state = 2; //Ready 
            
        //Glow the LEDs 
        compute_LED_status(new_status,&Data_Sensed_LLC_Core0);
       
        //-------------- BLE Indication to Mobile App - START ---------------------
        //1) Indicate the Wifi Scanning, No of Access Points to the BLE App
        if(indicateToBLEScanDone){
            ESP_LOGD("Wifi-Dhruv","Value of s_reads_remaining %d",numberOfAccessPoints);
            indicate_scan_count(numberOfAccessPoints);  // [0x01, count]
            indicateToBLEScanDone = 0;
        }
        //2) Periodically Notify the Mobile App every 5 seconds when charging is started via BLE
        
        /**
         * @brief 
         * 1. This condition runs only when BLE is connected and notification for Charging sessiomn service 
         *    is enabled. 
         * 2. Task runs every 100ms so , 100*50 = 5000 ms / 5 sec
         * 3. A Function is called every 5 sec to send the notification to the BLE Device 
         * 4. Counter Resets to Zero 
         */
        counterNotify++;
        if(counterNotify == 50){
            if(global_conn_handle != BLE_HS_CONN_HANDLE_NONE && chargingStatusNotifyEnabled)
            {
                charging_session_info_ble();
            }
            counterNotify = 0;
        }
        
        //3) Here we Notify the Mobile App when the Stop Charging has been received and charging has been stopped
        if(indicateStopToBLE){
            ESP_LOGI("Main","Stop Notification to BLE");
            send_charging_session_notification_stop_charging(conn_handle, notify_charging_session_handle, STOP_CHARGING, 1);
            ReceivedStopFromBLE = false;
            indicateStopToBLE = 0;
        }

        //4) Nofication to the Mobile App when the Start Charging has been received from Offline Pin.
        if(notifyBLEstartOffline == 1 && global_conn_handle != BLE_HS_CONN_HANDLE_NONE){
            ESP_LOGI("Main","Start Notification to BLE");
            send_charging_session_notification_other(conn_handle, notify_charging_session_handle, CHARGING_PIN, 1);
            notifyBLEstartOffline = 0;
        }
        else if(notifyBLEstartOffline == 2 && global_conn_handle != BLE_HS_CONN_HANDLE_NONE){
            send_charging_session_notification_other(conn_handle, notify_charging_session_handle, CHARGING_PIN, 0);
            notifyBLEstartOffline = 0;
        }
        //-------------- BLE Indication to Mobile App - END ---------------------

        // ----------------- CALCULATION OF GUN PER PHASE CURRENT - START ----------------
        if(securitySetting.chargerMode == OFFLINE){
            connectorConfiguration.gun_per_phase_current = calculate_min_gun_current_offline();
            grid_max_current = (1.3*connectorConfiguration.gun_per_phase_current); 
            // ESP_LOGI("GRID", "gun_per_phase_current = %d, grid_max_current = %.2f",
            //           connectorConfiguration.gun_per_phase_current, grid_max_current);
        }
        else if(securitySetting.chargerMode == ONLINE){
            connectorConfiguration.gun_per_phase_current = calculate_min_gun_current_online();
            grid_max_current = (1.3*connectorConfiguration.gun_per_phase_current); 
            // ESP_LOGI("GRID", "gun_per_phase_current = %d, grid_max_current = %.2f",
            //             connectorConfiguration.gun_per_phase_current, grid_max_current);
        }
        // ----------------- CALCULATION OF GUN PER PHASE CURRENT - END ---------------------

        if(canStatusCore0 == false)
            ESP_LOGE("Main","CAN is Faulty");

        //Reset ESP32 if charger Mode command then restart the charger 
        if(resetReceived == true && ((new_status == AVAILABLE || new_status == UNAVAILABLE))){
            esp_restart();
        }
    }
}

/**
 * @brief Configure GPIO for waveform output
 */
static void gpio_init(void)
{
 gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << EMERGENCY_STOP_PRESS),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE  // No ISR
    };
    gpio_config(&io_conf);

    // 2. Configure INTERNET_LED as output
    gpio_config_t output_conf1 = {
        .pin_bit_mask = (1ULL << INTERNET_LED),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE  // Not used for output
    };
    gpio_config(&output_conf1);

    // Optional: Set initial level LOW or HIGH
    gpio_set_level(INTERNET_LED, 0);


    // 3. Configure SUPPLY_LED as output
    gpio_config_t output_conf2 = {
        .pin_bit_mask = (1ULL << SUPPLY_LED),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE  // Not used for output
    };
    gpio_config(&output_conf2);

    // Optional: Set initial level LOW or HIGH
    gpio_set_level(SUPPLY_LED, 0);  


    // 4. Configure  as output
    gpio_config_t output_conf3 = {
        .pin_bit_mask = (1ULL << FAULT_GUNB_LED),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE  // Not used for output
    };
    gpio_config(&output_conf3);

    // Optional: Set initial level LOW or HIGH
    gpio_set_level(FAULT_GUNB_LED, 0);  

        // 5. Configure SUPPLY_LED as output
    gpio_config_t output_conf4 = {
        .pin_bit_mask = (1ULL << CS_GUNB_LED),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE  // Not used for output
    };
    gpio_config(&output_conf4);

    // Optional: Set initial level LOW or HIGH
    gpio_set_level(CS_GUNB_LED, 0);  
    //gpio_set_level(CS_GUNB_LED, 1);  

        // 6. Configure SUPPLY_LED as output
    gpio_config_t output_conf5 = {
        .pin_bit_mask = (1ULL << FAULT_GUNA_LED),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE  // Not used for output
    };
    gpio_config(&output_conf5);

    // Optional: Set initial level LOW or HIGH
    gpio_set_level(FAULT_GUNA_LED, 0);  

        // 7. Configure SUPPLY_LED as output
    gpio_config_t output_conf6 = {
        .pin_bit_mask = (1ULL << CS_GUNA_LED),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE  // Not used for output
    };
    gpio_config(&output_conf6);

    // Optional: Set initial level LOW or HIGH
    gpio_set_level(CS_GUNA_LED, 0);  // Set LED OFF initially
    //gpio_set_level(CS_GUNA_LED, 1);  // Set LED OFF initially


    //8. Configure GPIO_BATTERY as output
    gpio_config_t output_conf7 = {
        .pin_bit_mask = (1ULL << GPIO_BATTERY),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE  // Not used for output
    };
    gpio_config(&output_conf7);

    gpio_set_level(GPIO_BATTERY,0);     //Set Initially Off 
}

/**
 * @brief Configure and start GPTimer
 *
 * 1. Creates a new general-purpose timer instance.
 * 2. Configures the timer to count up with the resolution of 1 tick = 1 microseconds.
 * 3. Registers an ISR callback function to run when the timer alarm triggers.
 * 4. Enables the timer hardware.
 * 5. Sets an alarm to trigger every 1 ms (auto-reload enabled) using the value of TIMER_PERIOD_US.
  *    This means the timer will generate an interrupt every 1000 ticks (1 ms).
  *    The ISR toggles a GPIO pin and notifies the CAN task.
 * 6. Starts the timer so it begins counting and generating interrupts.
 */
static void gptimer_init_and_start(gptimer_handle_t *timer,
                                   uint32_t period_us,
                                   gptimer_alarm_cb_t callback)
{
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT, // Uses APB clock
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000,           // 1 tick = 1 us
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, timer));

    gptimer_event_callbacks_t cbs = {
        .on_alarm = callback,
    };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(*timer, &cbs, NULL));

    ESP_ERROR_CHECK(gptimer_enable(*timer));

    gptimer_alarm_config_t alarm_config = {
        .alarm_count = period_us,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = true,
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(*timer, &alarm_config));
    ESP_ERROR_CHECK(gptimer_start(*timer));
}


bool should_charge_battery(float batteryVoltage, LLC_Data_t s) 
{
    static bool preValue = false;
    if(firstTimeConfigData.noOfPhases == SINGLE_PHASE_AC){
        if((batteryVoltage >= BATTERY_VOLTAGE_CUTOFF) && 
           is_grid_voltage_in_range(s.phaseA_voltage)) {
            preValue = true;
            return true;  // charge
            // preValue = false;
            // return false;  // Not charge
        }
        else if((batteryVoltage < BATTERY_VOLTAGE_CUTOFF) || gridOut15Min) {
            preValue = false;
            return false; // stop charging
            // preValue = true;
            // return true;  // charge
        }
    }
    else if(firstTimeConfigData.noOfPhases == THREE_PHASE_AC){
        if((batteryVoltage >= BATTERY_VOLTAGE_CUTOFF) &&
           is_grid_voltage_in_range(s.phaseA_voltage) &&
           is_grid_voltage_in_range(s.phaseB_voltage) &&
           is_grid_voltage_in_range(s.phaseC_voltage)) {
            preValue = true;
            return true;
        }
        else if((batteryVoltage < BATTERY_VOLTAGE_CUTOFF) || gridOut15Min) {
            preValue = false;
            return false;
        }
    }

    return preValue; // default
}

// ---------- minimal helper implementations (illustrative) for Fault Determination ----------
/**
 * @brief Check if grid voltage fault has occurred.
 *
 * This function monitors grid voltages (A, B, C) over time and determines
 * whether they are out of the acceptable range for a sufficient duration 
 * to be considered a fault.
 *
 * - In SINGLE PHASE mode: Only phase A voltage is monitored.
 * - In THREE PHASE mode: Any one of the three voltages (A, B, or C) going 
 *   out of range can trigger a fault.
 *
 * The decision also depends on the connector status:
 *   - If CONNECTOR_CHARGING: A voltage must be out of range continuously
 *     for **60 seconds** (60000 ms) before fault is declared.
 *   - If NOT CHARGING: A voltage must be out of range continuously
 *     for **1 second** (1000 ms) before fault is declared.
 *
 * The function is called periodically (e.g., every 100 ms),
 * and it uses static counters to accumulate consecutive out-of-range time.
 *
 * @param[in]  s           Pointer to LLC data structure containing phase voltages
 * @param[in]  phaseType   PHASE_SINGLE or PHASE_THREE
 * @param[in]  status      Connector status (e.g., CHARGING or IDLE)
 * @param[in]  delta_ms    Time step in ms between calls (e.g., 100 ms)
 *
 * @return true if fault condition detected, false otherwise
 */
bool check_grid_voltage_fault(const LLC_Data_t *s,
                              noOfPhasesEnum phaseType,
                              connector_status_t status) 
{
    // --- Persistent counters ---
    // These accumulate how long each phase voltage has been continuously out of range.
    // They retain their values between function calls (due to 'static').
    static uint32_t gridA_ms = 0;
    static uint32_t gridB_ms = 0;
    static uint32_t gridC_ms = 0;
    static uint32_t gridFaultyCounter = 0;
    static uint32_t gridFineCounter = 0;
    static bool gridStatusFine = true; 

    if (gridStatusFine == true){
        if (phaseType == SINGLE_PHASE_AC && status == CHARGING){
            if (is_grid_voltage_out_of_range(s->phaseA_voltage)){
                gridFaultyCounter++;
                if (gridFaultyCounter > 600){
                   gridStatusFine = false;
                   gridFaultyCounter = 0;
                }
            }
            else {
                gridFaultyCounter = 0;
            }
        }
        else if (phaseType == SINGLE_PHASE_AC && status != CHARGING){   
            if(is_grid_voltage_out_of_range(s->phaseA_voltage)){
                gridFaultyCounter++;
                if(gridFaultyCounter > 10){
                    gridStatusFine = false;
                    gridFaultyCounter = 0;
                }
            }
            else {
                gridFaultyCounter = 0;
            }
        }
        else if (phaseType == THREE_PHASE_AC && status == CHARGING){
            if(is_grid_voltage_out_of_range(s->phaseA_voltage) || is_grid_voltage_out_of_range(s->phaseB_voltage) || is_grid_voltage_out_of_range(s->phaseC_voltage)){
                gridFaultyCounter++;
                if(gridFaultyCounter > 600){
                    gridStatusFine = false;
                    gridFaultyCounter = 0;
                }
            }
            else {
                gridFaultyCounter = 0;
            }
        }
        else if(phaseType == THREE_PHASE_AC && status != CHARGING){
            if(is_grid_voltage_out_of_range(s->phaseA_voltage) || 
                is_grid_voltage_out_of_range(s->phaseB_voltage) || 
                is_grid_voltage_out_of_range(s->phaseC_voltage)){
                    gridFaultyCounter++;
                    if(gridFaultyCounter > 10){
                        gridStatusFine = false;
                        gridFaultyCounter = 0;
                    }
            }
            else {
                gridFaultyCounter = 0;
            }
        }
    }
    else {
        if (phaseType == SINGLE_PHASE_AC){
            if (is_grid_voltage_in_range(s->phaseA_voltage)){
                gridFineCounter++;
                if (gridFineCounter > 10){
                   gridStatusFine = true;
                   gridFineCounter = 0;
                }
            }
            else{
                gridFineCounter = 0;
            }
        }
        else if (phaseType == THREE_PHASE_AC){
            if (is_grid_voltage_in_range(s->phaseA_voltage)&&
                    is_grid_voltage_in_range(s->phaseB_voltage)&&
                    is_grid_voltage_in_range(s->phaseC_voltage)){
                gridFineCounter++;
                if (gridFineCounter > 10){
                   gridStatusFine = true;
                   gridFineCounter = 0;
                }
            }
            else{
                gridFineCounter = 0;
            }
        }
    }

    return gridStatusFine;
}


bool check_grid_current_fault(const LLC_Data_t *s,
                              noOfPhasesEnum phaseType) 
{
    // --- Persistent counters ---
    // These accumulate how long each phase voltage has been continuously out of range.
    // They retain their values between function calls (due to 'static').
    static uint32_t gridAcurrent_ms = 0;
    static uint32_t gridBcurrent_ms = 0;
    static uint32_t gridCcurrent_ms = 0;
    static uint32_t gridcurrentFaultyCounter = 0;
    static uint32_t gridcurrentFineCounter = 0;
    static bool gridCurrentFine = true; 

    //ESP_LOGW("GRID", "GRIDcURRENTfINE vALUE %d",gridCurrentFine);
    if (gridCurrentFine == true)
    {
        //ESP_LOGI("GRID", "Entered the First IF");
        if (phaseType == SINGLE_PHASE_AC){
            if ((s->phaseA_current) > grid_max_current){
                gridcurrentFaultyCounter++;
                if (gridcurrentFaultyCounter > 10){
                   gridCurrentFine = false;
                   gridcurrentFaultyCounter = 0;
                }
            }
        }
        else if (phaseType == THREE_PHASE_AC){
            if((s->phaseA_current) > grid_max_current|| 
                (s->phaseB_current) > grid_max_current || 
                (s->phaseC_current) > grid_max_current){
                    ESP_LOGW("Fault", "Grid current exceeded limit! ""PhaseA=%.2f, PhaseB=%.2f, PhaseC=%.2f, Limit=%.2f",s->phaseA_current, s->phaseB_current, s->phaseC_current, grid_max_current);
                    gridcurrentFaultyCounter++;
                    if(gridcurrentFaultyCounter > 10){
                        gridCurrentFine = false;
                        gridcurrentFaultyCounter = 0;
                }
            }
        }
    }
    else {
       // ESP_LOGI("GRID", "Entered the First Else");
        if (phaseType == SINGLE_PHASE_AC){
            if ((s->phaseA_current) <= grid_max_current){
                gridcurrentFaultyCounter++;
                if (gridcurrentFaultyCounter > 10){
                   gridCurrentFine = true;
                   gridcurrentFaultyCounter = 0;
                }
            }
        }
        else if (phaseType == THREE_PHASE_AC){
            if((s->phaseA_current) <= grid_max_current && 
                (s->phaseB_current) <= grid_max_current && 
                (s->phaseC_current) <= grid_max_current){
                    ESP_LOGW("Fault", "Grid current Under limit! ""PhaseA=%.2f, PhaseB=%.2f, PhaseC=%.2f, Limit=%.2f",s->phaseA_current, s->phaseB_current, s->phaseC_current, grid_max_current);
                    gridcurrentFaultyCounter++;
                    if(gridcurrentFaultyCounter > 10){
                        gridCurrentFine = true;
                        gridcurrentFaultyCounter = 0;
                }
            }
        }
    }

    //ESP_LOGW("GRID", "GRIDcURRENTfINE Returned %d",gridCurrentFine);
    return gridCurrentFine;
}

bool check_ne_voltage_fault(const LLC_Data_t *s,
                              uint8_t status) 
{
    // --- Persistent counters ---
    // These accumulate how long each phase voltage has been continuously out of range.
    // They retain their values between function calls (due to 'static').
    static uint32_t neFaultyCounter = 0;
    static uint32_t neFineCounter = 0;
    static bool neFine = true; 
   
    if(neFine == true){
        if (is_ne_voltage_out_of_range(s->ne_voltage) && status){
            neFaultyCounter++;
            if (neFaultyCounter > 10){
                neFine = false;
                neFaultyCounter = 0;
            }
        }
    }
    else{
        if (is_ne_voltage_in_range(s->ne_voltage) || status == DISABLED){
            neFineCounter++;
            if (neFineCounter > 10){
                //neFine = false;
                neFine = true;
                neFineCounter = 0;
            }
        }
    }

    return neFine;
}

bool check_rcmu_current_fault(const LLC_Data_t *s,
                              uint8_t status) 
{
    // --- Persistent counters ---
    // These accumulate how long each phase voltage has been continuously out of range.
    // They retain their values between function calls (due to 'static').
    static uint32_t rcmuFaultyCounter = 0;
    static uint32_t rcmuFineCounter = 0;
    static bool rcmuFine = true; 
   
    if(rcmuFine == true){
        if (is_rcmu_current_out_of_range(s->rcmu) && status){
            rcmuFaultyCounter++;
            if (rcmuFaultyCounter > 10){
                rcmuFine = false;
                rcmuFaultyCounter = 0;
            }
        }
    }
    else{
        if (is_rcmu_current_in_range(s->rcmu) || status == DISABLED){
            rcmuFineCounter++;
            if (rcmuFineCounter > 10){
                rcmuFine = true;
                //rcmuFine = false;
                rcmuFineCounter = 0;
            }
        }
    }

    return rcmuFine;
}

bool check_emergency_fault()
{
    // --- Persistent counters ---
    // These accumulate how long each phase voltage has been continuously out of range.
    // They retain their values between function calls (due to 'static').
    static uint32_t emFaultyCounter = 0;
    static uint32_t emFineCounter = 0;
    static uint32_t emStopCounter = 0;
    static bool emFine = true; 
    int emergency_state = gpio_get_level(EMERGENCY_STOP_PRESS);
    //printf("Level of EM %d \n",emergency_state);

    if(emergency_state == 1 && e_stopped_press == false)
    {
        emStopCounter++;
        if(emStopCounter > 10){
            e_stopped_press = true;
            emStopCounter = 0;
        }
    }
    else{
        if(emergency_state == 0){
        emStopCounter++;
        if(emStopCounter > 10){
            e_stopped_press = false;
            emStopCounter = 0;
        }
      }
    }
    return e_stopped_press;
}

bool check_cp_fault(const LLC_Data_t *s,connector_status_t status)
{
    // --- Persistent counters ---
    // These accumulate how long each phase voltage has been continuously out of range.
    // They retain their values between function calls (due to 'static').
    static uint32_t cpStateFaultyCounter = 0;
    static uint32_t cpStateFineCounter = 0;
    static bool cpStateFine = true;  //Fine

    if(cpStateFine == true){
        if ((s->cp_state == CP_STATE_E) || (s->cp_state == CP_STATE_A && status == CHARGING)){
            cpStateFaultyCounter++;
            if (cpStateFaultyCounter > 10){
                cpStateFine = false;
                cpStateFaultyCounter = 0;
            }
        }
    }
    else{
        if((s->cp_state != CP_STATE_E) && (s->cp_state != CP_STATE_A 
            || (s->cp_state == CP_STATE_A && status!=CHARGING)))
            {
            cpStateFineCounter++;
            if (cpStateFineCounter > 10){
                cpStateFine = true;
                cpStateFineCounter = 0;
            }
        }
    }
    return cpStateFine;
}
// ------------------------------------------------------------------------

// ---------- minimal helper implementations (illustrative) for Unavailability Determination ----------
bool charger_mode_determination(chargerModeEnum value)
{
    if(value == ONLINE)
        return true;
    else 
        return false;
}

// ---------- minimal helper implementation (illustrative) for Unavailability Determination
connector_status_t compute_connector_status(const LLC_Data_t *s,
                                            bool auth,
                                            bool avail,
                                            bool fault,
                                            connector_status_t prev)
{

    // ---------- 3. Available ----------
    if (can_become_available(auth,fault,avail,&Data_Sensed_LLC_Core0,prev,securitySetting.ftuMode,securitySetting.chargerMode))
    {
        return AVAILABLE;
    }

    // ---------- 4. Preparing ----------
    else if (can_become_preparing(auth,fault,avail,&Data_Sensed_LLC_Core0,prev))
    {
        return PREPARING;
    }

    // ---------- 5. Charging ----------
    else if (can_start_charging(fault,auth,avail,prev,&Data_Sensed_LLC_Core0))
    {
        return CHARGING;
    }

    // // ---------- 6. Finishing ----------
    else if (can_become_finishing(fault,auth,avail,prev)) {
        return FINISHING;
    }

        // ---------- 1. Faulted ----------
    else if (fault && prev!=CHARGING) {
        return FAULTED;   // Faulty
    }

    // ---------- 2. Unavailable ----------
    else if (!avail && prev != CHARGING) {
        //ESP_LOGI("Main","Came into Unavailable");
        return UNAVAILABLE;   // Connector unavailable
    }

    // ---------- 7. Default ----------
    ESP_LOGI("Main","Came into Default Unavailable");
    return UNAVAILABLE;
}

bool determine_authentication_status() 
{

    static bool RFIDAuthenticationSuccessful = false;
    static bool OTPAuthenticationSuccessful = false;
    static bool offlineAuthenticationSuccess = false;
    static bool userRFIDMatchSuccess = false;
    static bool userRFIDStopMatchSuccess = false;

    //For charging Termination 
    static bool chargingSessionTerminated = false;

   if(fault == true || available == false){
       //Reset The variables
       //....... To Do
        ocpp_data.remoteStartStatusFromOCPPServerConn1 = false; //Added 16 Oct
        RFIDAuthenticationSuccessful = false;
        OTPAuthenticationSuccessful = false;
        offlineAuthenticationSuccess = false;
        userRFIDMatchSuccess = false;
        chargingSessionTerminated = false;
        //ESP_LOGI("Auth","Entered Inside Fault == true case");
        return 0;
   }

   //Catered for 5 mins Gun not plugged in Preparing State
   if(auth == true && fiveSecPassInPreparingState == true)
    {
        ESP_LOGE("Auth","Five Minute Passed, Setting Authentication to Zero");
        ESP_LOGE("Auth","fiveSecPassInPreparingState set to true");
        //fiveSecPassInPreparingState = false;
        OTPAuthenticationSuccessful = false;
        RFIDAuthenticationSuccessful = false;
        memset(rfid_data.rfid_tag[0], 0, sizeof(rfid_data.rfid_tag[0])); 
        //ESP_LOGW("Auth","Rfid_tag After memset %s",rfid_data.rfid_tag[0]);
        return 0;
    }
  
    switch(securitySetting.chargerMode) {
        
        case OFFLINE : 
        {
            if(securitySetting.ftuMode == ENABLED){
                //ESP_LOGI("Value","Entered in FTU Case");
                return 1;
            }
            else  
            {
                chargingSessionTerminated = (localGracefulTerminationByUser ||
                                            localGracefulTerminationByEV || 
                                            ReceivedStopFromBLE ||
                                            ocpp_data.remoteStopStatusFromOCPPServerConn1) ? true : false;

                if(chargingSessionTerminated == true && auth == true)
                {
                    RFIDAuthenticationSuccessful = false;
                    OTPAuthenticationSuccessful = false;
                    offlineAuthenticationSuccess = false;
                    userRFIDMatchSuccess = false;
                    chargingSessionTerminated = false;
                    ReceivedStopFromBLE = false;
                    ESP_LOGI("Value","Entered in else inside OFFLINE");
                    return 0;
                }
                
                //ESP_LOGI("Auth","fiveSecPassInPreparingState %u",fiveSecPassInPreparingState);
                if (auth == false && rfid_swipe_count_core0 == 1 && fiveSecPassInPreparingState == false)
                {
                    ESP_LOGI("Auth","Rfid_tag Inside UserRFIDCase memset %s",rfid_data.rfid_tag[0]);
                    ESP_LOGI("Auth","Rfid_tag 1 inside NVS memset %s",rfid_data.rfid_tag_nvs[0]);
                    ESP_LOGI("Auth","Rfid_tag 2 inside NVS memset %s", rfid_data.rfid_tag_nvs[1]);

                    userRFIDMatchSuccess = ((strcmp(rfid_data.rfid_tag[0], rfid_data.rfid_tag_nvs[0]) == 0) 
                                            ||(strcmp(rfid_data.rfid_tag[0], rfid_data.rfid_tag_nvs[1]) == 0))? true : false;
        
                    if(userRFIDMatchSuccess == false){
                        resetRFIDSwipeCountCore0 = true;
                    }
                    RFIDAuthenticationSuccessful = ((userRFIDMatchSuccess && (rfid_swipe_count_core0 == 1)))? true: false;
                    if(RFIDAuthenticationSuccessful == true)
                    {
                        //Storing the value of rfid tag in temporary variable with which 
                        // charging is started 
                        strcpy(authenticatedRFIDtag,rfid_data.rfid_tag[0]);
                    }
                }
                
                //Condition to cater for Stopping VIA rfid 
                else if(auth == true && rfid_swipe_count_core0 == 2) 
                {
                    ESP_LOGI("Auth","Rfid_tag 2 inside Stop RFID %s",rfid_data.rfid_tag[1]);
                    ESP_LOGI("Auth","authenticatedRFIDtag inside Stop RFID %s",authenticatedRFIDtag);

                    localGracefulTerminationByUser =((strcmp(rfid_data.rfid_tag[1],authenticatedRFIDtag) == 0))? true : false;
                    
                    if(localGracefulTerminationByUser == true){
                        ESP_LOGI("Auth", "Local Graceful Termination detected");
                        return 0;
                    }
                    else {
                        decrementRFIDswipecountCore0 = true;
                        return 1;
                    }
                }
                
                //Offline Pin
                if(auth == false && offlinePinReceived == true)
                {
                    OTPAuthenticationSuccessful = ((strcmp(securitySetting.offline_pin, offlinePinFromUser) == 0)) ? true : false;
                    //ESP_LOGI("Auth","\033[0;35mThe value of OTPAuthenticationSuccessful is %d\033[0m", OTPAuthenticationSuccessful);
                    
                    if(OTPAuthenticationSuccessful)
                        notifyBLEstartOffline = 1;
                    else 
                        notifyBLEstartOffline = 2;

                    offlinePinReceived = false;
                }
                    offlineAuthenticationSuccess = RFIDAuthenticationSuccessful || OTPAuthenticationSuccessful;
                    //ESP_LOGI("Auth","\033[0;35mThe value of userRFIDMatchSuccess is %d\033[0m", userRFIDMatchSuccess);
                    //ESP_LOGI("Auth","\033[0;35mThe value of RFIDAuthenticationSuccessful is %d\033[0m", RFIDAuthenticationSuccessful);
                    //ESP_LOGI("Auth","\033[0;35mThe value of offlineAuthenticationSuccess is %d\033[0m", offlineAuthenticationSuccess);
                    //ESP_LOGI("Value","Entered in else inside offlineAuthentication");    
                    return offlineAuthenticationSuccess;
                }
                break;
            }

        case ONLINE:
        {
            if(auth == true && ReceivedStopFromBLE == true)
            {
                ESP_LOGI("Auth","Entered in the first case of BLE Stop");
                localGracefulTerminationByUser = true;

                if(localGracefulTerminationByUser == true)
                {
                    ESP_LOGI("Auth", "Local Stop via BLE");
                    indicateStopToBLE = 1;
                    stopReason = reasonStopButtonBLE;
                    return 0;
                }
            }
            else if(auth == true && rfid_swipe_count_core0 == 2) 
            {
                ESP_LOGI("Auth","Rfid_tag 2 inside Stop RFID %s",rfid_data.rfid_tag[1]);
                ESP_LOGI("Auth","Online Tag already present %s",ocpp_data.onlineIdTag);

                localGracefulTerminationByUser =((strcmp(rfid_data.rfid_tag[1],ocpp_data.onlineIdTag) == 0))? true : false;
                    
                if(localGracefulTerminationByUser == true){
                    ESP_LOGI("Auth", "Local Stop via RFID detected");
                    stopReason = reasonRFID;
                    return 0;
                }
                else {
                    decrementRFIDswipecountCore0 = true;
                    return 1;
                }
            }
            else if((ocpp_data.remoteStartStatusFromOCPPServerConn1 || ocpp_data.authorizedOCPPServerConn1) && ocpp_data.remoteStopStatusFromOCPPServerConn1 == false){
                ESP_LOGW("Value","Entered in ONLINE Case -- 1");
                return 1;
            }
            else if(ocpp_data.remoteStopStatusFromOCPPServerConn1 == true){
                localGracefulTerminationByUser = true;
                stopReason = reasonRemoteStop;
                return 0;
            }

            break;
        }

        default : 
            break;
    }

    return 0;
}

bool determine_unavailability(bool availabilitySetByServer,   // 1 = available, 0 = unavailable
                              bool isOnlineMode,              // true = online, false = offline
                              bool localListPresent,          // 1 = present, 0 = absent
                              bool internetConnected,         // (can be extended later)
                              bool websocketConnected,        // 1 = connected, 0 = not connected
                              unavail_reason_t *reason)
{
    *reason = UNAV_NONE;   // default
   // ESP_LOGI("Unavail","Vlaue of isOnline Mode %d",isOnlineMode);

    if (isOnlineMode) {
        // Case 1: Online + no websocket + no local cache
        if (!websocketConnected && !localListPresent) {
     //       ESP_LOGI("Avail","Unavailable due to websocket/locallist");
            *reason = UNAV_NO_WS_NO_LOCAL;
            return false;               // unavailable
        }

        // Case 2: Online + OCPP server set availability = 0
        if (!availabilitySetByServer) {
            *reason = UNAV_SERVER_SET;
            return false;  // unavailable
        }
    }

    // Default: available
    return true;
}

bool determine_fault(const LLC_Data_t *s, uint8_t noOfPhases, uint8_t statusCan, connector_status_t c, faultDescriptionEnum *reason) 
{
    // --- 1. Emergency Stop Pressed ---
    // Connector is Faulty if the Emergency Stop button is pressed 
    bool emergency_stop_fault = check_emergency_fault();
    if(emergency_stop_fault){
        ESP_LOGE("Fault","Entered EM Fault");
        *reason = EMERGENCY_STOP; 
        return true; 
    }

    // --- 2. CP = E fault detection ---
    // If control pilot is stuck at state E, accumulate time.
    bool cp_state_fault = check_cp_fault(&Data_Sensed_LLC,c);
    if(cp_state_fault == false){
        ESP_LOGE("Fault","Entered CP State fault detection");
        *reason = FAULT_CP_E; 
        return true; 
    }

    // --- 3. Grid voltage monitoring ---
    bool grid_voltage_fault = check_grid_voltage_fault(&Data_Sensed_LLC, firstTimeConfigData.noOfPhases, c);
    if (grid_voltage_fault == false)
    {
        ESP_LOGE("Fault","Entered Grid voltage monitoring");
        *reason = FAULT_GRID_V; 
        return true; 
    }
    
    // --- 4. Grid current monitoring ---
    // Same logic as voltage, but for currents.
    bool grid_current_fault = check_grid_current_fault(&Data_Sensed_LLC, firstTimeConfigData.noOfPhases);
    if (grid_current_fault == false)
    {
        ESP_LOGE("Fault","Entered Grid current monitoring");
        *reason = FAULT_GRID_I; 
        return true; 
    }

    // --- 5. Neutral-to-Earth voltage monitoring ---
    bool ne_voltage_fault = check_ne_voltage_fault(&Data_Sensed_LLC,securitySetting.neVoltageFaultEnabled);
    if (ne_voltage_fault == false)
    {
        ESP_LOGE("Fault","Entered Neutral-to-Earth voltage");
        *reason = FAULT_NE_V; 
        return true; 
    }

    // --- 5. RCMU (Residual Current Monitoring Unit) check ---
    // Detect earth leakage currents
    bool rcmu_current_fault = check_rcmu_current_fault(&Data_Sensed_LLC,securitySetting.rcmuFaultEnabled);
    if (rcmu_current_fault == false)
    {
        ESP_LOGE("Fault","Entered  RCMU (Residual Current Monitoring Unit)");
        *reason = FAULT_RCMU_I; 
        return true; 
    }

    // --- 7. CAN BUS faulty ---
    if(canStatusCore0 == false){
        ESP_LOGE("Fault","Entered CAN BUS faulty");
        *reason = FAULT_CAN;
        return true;
    }

    // --- 8. No fault detected ---
    *reason = NO_FAULT;
    return false;
}

// --- Creating the Function to get Current from Rated Power - START --------------------------
uint8_t get_current_from_power(noOfPhasesEnum phase, const char *rated_power) {
    if (phase == SINGLE_PHASE_AC) {
        if (strcmp(rated_power, "7.4") == 0) return 32;
        if (strcmp(rated_power, "3.3") == 0) return 16;
    } 
    else if (phase == THREE_PHASE_AC) {
        if (strcmp(rated_power, "11") == 0) return 16;
        if (strcmp(rated_power, "22") == 0) return 32;
    }

    // Default if input does not match
    return 0; 
}

static float string_to_float(const char *power_str) {
    float value = 0.0f;
    sscanf(power_str, "%f", &value);       
    return roundf(value * 10.0f) / 10.0f; // keep 1 decimal
}

float get_current_from_offline_power(const char *power_str, uint8_t phases, const LLC_Data_t *data) {
    float power_W = string_to_float(power_str);   // kW
    float current  = 0.0f;
    // ESP_LOGW("Main","The value of power_W is %.1f",power_W);

    if (phases == 1) {
        // Use phase A voltage by default (could be parameterized if needed)
        float V = data->phaseA_voltage;
        current = (power_W*1000.0)/ V;
        if(current>250.0)
            current = 250.0;
        // ESP_LOGW("Main","Phase 1 The value of current is %.1f",current);    
    }
    else if (phases == 2) {
        float Vavg = (data->phaseA_voltage + data->phaseB_voltage + data->phaseC_voltage) / 3.0f;
        current = (power_W*1000.0) / (3.0f * Vavg);
        // ESP_LOGW("Main","Phase 2 The value of current is %.1f",current);
    }

    return roundf(current * 10.0f) / 10.0f;  // 1 decimal place
}

float get_current_from_online_power(float power, uint8_t phases, const LLC_Data_t *data) 
{
    float current  = 0.0f;

    if (phases == 1) {
        // Use phase A voltage by default (could be parameterized if needed)
        float V = data->phaseA_voltage;
        current = (power*1000.0) / V;
        if(current>250.0)
            current = 250.0;
        // ESP_LOGW("Main","Phase 1 The value of current from Online Power is %.1f",current);     
    }
    else if (phases == 2) {
        float Vavg = (data->phaseA_voltage + data->phaseB_voltage + data->phaseC_voltage) / 3.0f;
        current = (power*1000.0) / (3.0f * Vavg);
        // ESP_LOGW("Main","Phase 1 The value of current from Online Power is %.1f",current);     
    }

    return roundf(current * 10.0f) / 10.0f;  // 1 decimal place
}

static uint8_t calculate_min_gun_current_offline(void)
{
    // 1. From rated power
    uint8_t current_from_rated_power = get_current_from_power(
        firstTimeConfigData.noOfPhases,
        firstTimeConfigData.totalRatedPowerValue
    );
    //ESP_LOGW("Main","Current from Rated Power %d",current_from_rated_power);

    // 2. From gunACurrent (string to float, then to uint8)
    uint16_t gunA_I_uint = string_to_current(limitConfigData.gunACurrent);
   // ESP_LOGW("Main","gunACurrent %d",gunA_I_uint);

    // 3. From offline power
    uint16_t current_from_offline_power = get_current_from_offline_power(
        limitConfigData.gunAPower,
        firstTimeConfigData.noOfPhases,
        &Data_Sensed_LLC_Core0
    );
    //ESP_LOGW("Main","current_from_offline_power %d",current_from_offline_power);


    // Take minimum of the three
    uint8_t min_current = current_from_rated_power;
    if (gunA_I_uint < min_current) {
        min_current = gunA_I_uint;
    }
    if (current_from_offline_power < min_current) {
        min_current = current_from_offline_power;
    }

    return min_current;
}

static uint8_t calculate_min_gun_current_online(void)
{
    // 1. From rated power
    uint8_t current_from_rated_power = get_current_from_power(
        firstTimeConfigData.noOfPhases,
        firstTimeConfigData.totalRatedPowerValue
    );
    // ESP_LOGW("Main","Current from Rated Power %d",current_from_rated_power);

    // 2. From gunACurrent (string to float, then to uint8)
    uint16_t gunA_I_uint = string_to_current(limitConfigData.gunACurrent);
    // ESP_LOGW("Main","gunACurrent %d",gunA_I_uint);

    // 3. From online GunACurrent (OCPP current limit directly)
    uint16_t online_gunA_I_uint = (uint8_t)(ocpp_data.ocppGunACurrentLimit);
    // ESP_LOGW("Main","online_gunA_I_uint %d",online_gunA_I_uint);

    // 4. From offline power
    uint16_t current_from_offline_power = get_current_from_offline_power(
        limitConfigData.gunAPower,
        firstTimeConfigData.noOfPhases,
        &Data_Sensed_LLC_Core0
    );
    // ESP_LOGW("Main","current_from_offline_power %d",current_from_offline_power);

    // 5. From OCPP Power
    uint16_t current_from_online_power = get_current_from_online_power(
        ocpp_data.ocppGunAPowerLimit,
        firstTimeConfigData.noOfPhases,
        &Data_Sensed_LLC_Core0
    );
    // ESP_LOGW("Main","current_from_online_power %d",current_from_online_power);

    // Take minimum of all five
    uint8_t min_current = current_from_rated_power;

    if (gunA_I_uint < min_current) {
        min_current = gunA_I_uint;
    }
    if (online_gunA_I_uint < min_current) {
        min_current = online_gunA_I_uint;
    }
    if (current_from_offline_power < min_current) {
        min_current = current_from_offline_power;
    }
    if (current_from_online_power < min_current) {
        min_current = current_from_online_power;
    }

    return min_current;
}

// --- END -----------------------------------------------------------------------------------

void compute_LED_status(connector_status_t conStatus, const LLC_Data_t *s)
{
    static int blink_counter = 0;
    static bool charging_led_state = false;

    bool current_above_2A = (s->phaseA_current > 2.0f) ||
                            (s->phaseB_current > 2.0f) ||
                            (s->phaseC_current > 2.0f);
    

    // ----------- Supply LED -----------
    if(firstTimeConfigData.noOfPhases == SINGLE_PHASE_AC){
        if(is_grid_voltage_in_range(s->phaseA_voltage))
        {
            gpio_set_level(SUPPLY_LED, 1);
        }
        else
        {
            gpio_set_level(SUPPLY_LED, 0);
        }
    }

    if(firstTimeConfigData.noOfPhases == THREE_PHASE_AC){
        if(is_grid_voltage_in_range(s->phaseA_voltage)
            && is_grid_voltage_in_range(s->phaseB_voltage)
            && is_grid_voltage_in_range(s->phaseC_voltage))
        {
            gpio_set_level(SUPPLY_LED, 1);
        }
        else
        {
            gpio_set_level(SUPPLY_LED, 0);
        }
    }

    if(conStatus == PREPARING){
        gpio_set_level(CS_GUNB_LED, 1);
        gpio_set_level(FAULT_GUNB_LED, 1);
    }
    else
    {
        //---------- 1. Fault LED ----------
        if (conStatus == FAULTED) {
            gpio_set_level(FAULT_GUNB_LED, 1);
        } else {
            gpio_set_level(FAULT_GUNB_LED, 0);
        }

        // ---------- 2. Charging LED ----------
        
        if (conStatus == CHARGING && current_above_2A) {
            // Increment counter each 100 ms call
            blink_counter++;
            if (blink_counter >= 5) { 
                charging_led_state = !charging_led_state;  // toggle
                blink_counter = 0;  // reset
            }
            gpio_set_level(CS_GUNB_LED, charging_led_state);

        }
        else if (conStatus == FINISHING ||
                (conStatus == CHARGING &&
                (s->cp_state == CP_STATE_B || !current_above_2A)))
        {
            // Turn OFF charging LEDs
            gpio_set_level(CS_GUNB_LED, 1);
            charging_led_state = false;
            blink_counter = 0;
        }
        else {
            gpio_set_level(CS_GUNB_LED, 0);
            charging_led_state = false;
            blink_counter = 0;
        }
    }

    // ---------- 3. Internet LED ----------
    if(ocpp_data.ocppInternetConnected == 1 && ocpp_data.ocppWebsocketConnected == 1) {
        gpio_set_level(INTERNET_LED, 1);
    } else {
        gpio_set_level(INTERNET_LED, 0);
    }
}

void config_rfid_system(const char *rfidTag,int swipeCount)
{
    if(swipeCount == 1)
        send_rfid_setting_notification(rfid_data.rfid_tag[0],conn_handle,notify_rfid_setting_handle,RFID_SET,1,swipeCount);
    else if(swipeCount == 2)
        send_rfid_setting_notification(rfid_data.rfid_tag[1],conn_handle,notify_rfid_setting_handle,RFID_SET,1,swipeCount);

}

// Function to determine system state based on RFID configurations
rfidActiveEnum getSystemActiveState(bool value1, bool value2,connector_status_t status) 
{
    uint8_t active = INACTIVE;

    // Current logic: Active if either RFID configuration is ON
    if (value1) {
        active = ACTIVE_WITH_CONFIGURATION_1;
        //Need to add the condition for connector Status
    }
    else if(value2) {
        active = ACTIVE_WITH_CONFIGURATION_2;
        //Need to add the condition for connector Status
    }
    else if((status == AVAILABLE || (status == CHARGING && rfid_swipe_count_core0 == 1) || 
            (status == PREPARING && (Data_Sensed_LLC_Core0.cp_state == CP_STATE_B || Data_Sensed_LLC_Core0.cp_state == CP_STATE_C || Data_Sensed_LLC_Core0.cp_state == CP_STATE_D) && (rfid_swipe_count_core0 == 0))) 
            &&((securitySetting.chargerMode == ONLINE) || (securitySetting.chargerMode == OFFLINE && securitySetting.ftuMode == DISABLED)))
    {
        active = ACTIVE_WITH_CONNECTOR_STATUS;
    }
    else {
        active = INACTIVE;
    }

    return active;
}

//Function to notify charging session to the BLE App 
void charging_session_info_ble()
{
    uint8_t notifyData[185] = {0};
    notifyData[0] = 0x03;                   //Command Byte 

    int idx = 1;

    notifyData[idx++] = 0x01;               //Length of Connector State 
    notifyData[idx++] = new_status;         //Connector State 
    notifyData[idx++] = 0x01;               //Length of Websocket Connection
    notifyData[idx++] = (ocpp_data.ocppWebsocketConnected == true)? 0x01 : 0x00;    //Value of Websocket Connection

    notifyData[idx++] = 0x01;               //Length of Connector Id
    notifyData[idx++] = 1;                  //ConnectorId

    
    ESP_LOGI("BLE_NOTIFY", "\x1b[34m---- Charging Session Info ----\x1b[0m");   // Blue
    ESP_LOGI("BLE_NOTIFY", "\x1b[35mConnector State: %d\x1b[0m", new_status);     // Pink
    ESP_LOGI("BLE_NOTIFY", "\x1b[34mWebsocket Connected: %s\x1b[0m", 
             ocpp_data.ocppWebsocketConnected ? "true" : "false");                // Blue
    ESP_LOGI("BLE_NOTIFY", "\x1b[35mConnector ID: %d\x1b[0m", 1);                 // Pink

    if(new_status == CHARGING)
    {
        //1) Grid Voltage R     
        char str[10];                                       // Enough for typical float representation
        snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseA_voltage);            
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1];
        ESP_LOGI("BLE_NOTIFY", "\x1b[34mGrid Voltage R: %s\x1b[0m", str);

        //2) Grid Voltage B
        snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseB_voltage);    
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1];
        ESP_LOGI("BLE_NOTIFY", "\x1b[34mGrid Voltage Y: %s\x1b[0m", str);

        //3) Grid Voltage Y
        snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseC_voltage);
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1];
        ESP_LOGI("BLE_NOTIFY", "\x1b[34mGrid Voltage B: %s\x1b[0m", str);

        //4) Grid Current R
        snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseA_current);
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1];
        ESP_LOGI("BLE_NOTIFY", "\x1b[35mGrid Current R: %s\x1b[0m", str);
                
        //5) Grid Current S
        snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseB_current);
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1];
        ESP_LOGI("BLE_NOTIFY", "\x1b[35mGrid Current Y: %s\x1b[0m", str);
        
        //6) Grid Current T
        snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseC_current);
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1];
        ESP_LOGI("BLE_NOTIFY", "\x1b[35mGrid Current B: %s\x1b[0m", str);
        
        //7) Temperature
        snprintf(str, sizeof(str), "%d", Data_Sensed_LLC_Core0.temperature);
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1];
        ESP_LOGI("BLE_NOTIFY", "\x1b[35m Temperature: %s\x1b[0m", str);
        
        //8)Energy Data
        snprintf(str, sizeof(str), "%.2f",sessionWh);
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1];
        ESP_LOGI("BLE_NOTIFY", "\x1b[35mEnergy Data %s\x1b[0m", str);
        
        //9) Instantaneous Power
        snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.instantaneous_power);
        notifyData[idx++] = strlen(str);                       // Length of the string
        memcpy(&notifyData[idx], str, strlen(str));
        idx += notifyData[idx - 1]; 
        ESP_LOGI("BLE_NOTIFY", "\x1b[35mPower: %s\x1b[0m", str);
    }
    send_data_notification(conn_handle, notify_charging_session_handle, notifyData, idx);
}

void initialize_logging() {
    // Set the log level specifically for the UART_TAG
    esp_log_level_set(MCU_COMM_TAG, ESP_LOG_INFO);
    esp_log_level_set(TIME_TAG, ESP_LOG_INFO);
}

void ADCInit(void){
    esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_12, ADC_WIDTH_BIT_12, 0, &adc1_chars);
    ESP_ERROR_CHECK(adc1_config_width(ADC_WIDTH_BIT_12));
    ESP_ERROR_CHECK(adc1_config_channel_atten(ADC1_CHANNEL_7, ADC_ATTEN_DB_12));
}

// Main Function
void app_main(void)
{
    /**
     * @section NVS
     * @brief Non-Volatile Storage Initialization
     *
     * NVS is mandatory for:
     * - Wi-Fi (storing SSID/password)
     * - BLE (bonding, pairing info, keys, calibration)
     * - Application data
     */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());   /**< Erase NVS if corrupted or outdated */
        ESP_ERROR_CHECK(nvs_flash_init());    /**< Re-initialize NVS */
    }
    /* Just for testing and debugging */
    initialize_logging();
    
    //Load the First Time Configuration From NVS
    load_first_time_config_from_nvs();

    ble_init();  //✅ BLE always runs (pinned to Core 0)

    if (firstTimeConfigData.ftcSettingFlagDone != 1)
    {
        /**
         * 🚨 Case 1: Charger is NOT CONFIGURED
         *
         * - Do NOT initialize any peripherals (CAN, GPIO, timers, etc.)
         * - Only start BLE GATT Server so the mobile app can perform "First Time Configuration"
         * - Charger will remain in BLE mode until configuration is completed
         */
        ESP_LOGW("CONFIG", "First Time Configuration not done. Staying in BLE mode...");
    }
    else
    {
        /**
         * ✅ Case 2: Charger is CONFIGURED
         *
         * - Retrieve charger configuration from NVS (permanent memory)
         * - Possible parameters:
         *      - Single Gun or Dual Gun
         *      - Single Phase or Three Phase
         *      - Online or Offline
         *      - Rated Power
         *      - FTU enabled in Offline Mode
         */
        ESP_LOGW("CONFIG", "First Time Configuration done. Initializing peripherals...");
        load_security_setting_from_nvs();   // Read all saved config data
        load_limit_setting_from_nvs();      //Read all the Saved Limit Settings
        fetch_rfid_from_nvs();              //Read the RFID tags 
        load_session_energy_from_nvs(&energy_read);

        /**
         * Offline Mode Configuration (retrieved from NVS):
         * - FTU mode or Authenticated mode
         * - Offline current & power limit per connector (defaults = max)
         * - RFID-A, RFID-B, Offline PIN (defaults = empty/null)
         * - Rated Power
         *
         * Online Mode Configuration (retrieved from NVS):
         * - Internet + OCPP connection establishment
         * - SSID (default empty)
         * - Password (default empty)
         * - connectionURL (default empty)
         * - Host (default empty)
         * - Port Number (default empty)
         * - WebSocket connection type (default empty)
         *
         * These values guide how CAN, MQTT, Wi-Fi, and Charging Logic will initialize.
         */
        ESP_LOGI("Main","The value of energy_read at Power Up is %.2f",energy_read);

        // ✅ CAN setup (communication with LLC, MCU, etc.)
        twai_setup();

        // ✅ Initialize GPIO pin(s) used for toggling (Emergency Stop, LEDs)
        gpio_init();

        //UART Initialization for OCPP Communication & RFID Communication
        init_uart(EM18_UART_PORT, EM18_UART_TXD, EM18_UART_RXD, 9600); // RFID UART

        //Create a mutex for RFID Data from Core1
        rfid_handle = xSemaphoreCreateMutex();
        if (rfid_handle == NULL) {
            ESP_LOGE("MUTEX", "Failed to create LLC Data mutex");
        }

        //Create a mutex for CAN Data from Core1
        can_handle = xSemaphoreCreateMutex();
        if (can_handle == NULL) {
            ESP_LOGE("MUTEX", "Failed to create LLC Data mutex");
        }

        /**
         * 🔄 Task Assignments Across Cores
         *
         * - CAN Task → pinned to Core 1
         * - (Future) RFID Task → planned on Core 1
         * - Main Application Task → pinned to Core 0
         * - BLE Host Task → already pinned to Core 0 inside ble_init()
         */
        xTaskCreatePinnedToCore(main_task, "main_task", 4096, NULL, 5, &main_task_handle, 0);
        xTaskCreatePinnedToCore(can_task, "can_task", 2048, NULL, 5, &can_task_handle, 1);
        xTaskCreatePinnedToCore(uart_rfid_rx_task, "rfid_task", 4096, NULL, 1, &rfid_task_handle, 1);

        /**
         * 🕒 Timer Setup
         * Update Dhruv - Use only 1 timer 
         * Core Timer → 1 ms period (high-frequency tasks, e.g., real-time sensing)      
         */
        gptimer_handle_t core_timer;
        gptimer_init_and_start(&core_timer, 1000, core_timer_callback);      // 1 ms

        if(securitySetting.chargerMode == ONLINE) {
            ESP_LOGI("MODE", "Operating in ONLINE mode");
            
            if(wifi_storage_load_current(connected_ssid,connected_password))
            {
                strcpy(SSID,connected_ssid);
                strcpy(Password,connected_password);
                ESP_LOGI("WiFi", "SSID: %s", SSID);
                ESP_LOGI("WiFi", "Password: %s", Password);
            }
            //Copying the String of Default Values here  -- might come ender else
            strcpy(SSID,connected_ssid);
            strcpy(Password,connected_password);
            
            // Bring up Wi-Fi plumbing (NVS, netif, events, driver)
            wifi_task_init();
            // Start the 1 Hz WiFi_Task on core 0 (priority 4)
            wifi_task_start();

            ble_wifi_bridge_init();

            while(connectedToSSID == 0 || googlePingFine == 0){
                vTaskDelay(pdMS_TO_TICKS(100));
            }
            /*
            get time from sntp server and write it to the internal RTC.
            */
            static uint8_t sntp_time_set = 0;
            while(sntp_time_set == 0) {
                sntp_time_set = sync_time();

                if(sntp_time_set){
                    // Added for testing purpose
                    char *ts = get_current_timestamp_utc();
                    if (ts) {
                        ESP_LOGI(TIME_TAG, "UTC Timestamp: %s", ts);
                        free(ts);
                    }
                }
                vTaskDelay(pdMS_TO_TICKS(100));
            }
            //Initialize the UART for OCPP Communication   
            ESP_LOGI("OCPP","Reaching to the Initialization of OCPP Task");
            initOcppUartAndCreateTask();
        }
        else if(securitySetting.chargerMode == OFFLINE){
            ESP_LOGI("MODE", "Operating in OFFLINE mode");
            if(securitySetting.ftuMode == ENABLED) {
                ESP_LOGI("MODE", "FTU Mode is ENABLED");
            } else {
                ESP_LOGI("MODE", "FTU Mode is DISABLEDble_wifi_bridge_init, Hence we need authentication Mode");
            }
        }
    }
    while(1){
        ESP_LOGI("Value","Auth is %d", auth);
        ESP_LOGI("Value","fault is %d", fault);
        // ESP_LOGI("Value","Available is %d", avail);
        // ESP_LOGI("Value","prev is %d", prev);
        // ESP_LOGI("Value","CP State is %d", s->cp_state);
        // ESP_LOGW("Value","enteredFinishingFirstTime is %d", enteredFinishingFirstTime);
        // ESP_LOGW("Main","The Value of OCPP Remote Start Authentication: %d",ocpp_data.remoteStartStatusFromOCPPServerConn1);
        // ESP_LOGI("Limit", "Limit Current Gun A: %s",limitConfigData.gunACurrent);
        // ESP_LOGI("Limit", "Limit Current Gun B: %s",limitConfigData.gunBCurrent);
        // ESP_LOGI("Limit", "Limit Power Gun A: %s",limitConfigData.gunAPower);
        // ESP_LOGI("Limit", "Limit Power Gun B: %s",limitConfigData.gunBPower);
    
        // ESP_LOGI("CAN_RX", "Currents: A=%.1f, B=%.1f, C=%.1f",
        //             Data_Sensed_LLC_Core0.phaseA_current,
        //             Data_Sensed_LLC_Core0.phaseB_current,
        //             Data_Sensed_LLC_Core0.phaseC_current);
        // ESP_LOGW("Main","The Value of Int value at ADC is : %d",batteryVoltageValueInt);
        // ESP_LOGW("Main","The Value of Float value at ADC is : %.2f",batteryVoltageValuefloat);
        // ESP_LOGW("Main","Average Value %0.2f",batteryVoltageAvg);
        // ESP_LOGW("Main","Level of GPIO %d",levelGPIO);
        // ESP_LOGW("Main","GridOut Counter %d",gridOutCounter);
        // ESP_LOGW("Main","The Value of GooglePinFlag is : %d",googlePingFine);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
