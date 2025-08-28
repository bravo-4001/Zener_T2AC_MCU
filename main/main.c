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
SemaphoreHandle_t mutex_handle;

connector_status_t status = AVAILABLE;

uint16_t global_conn_handle = BLE_HS_CONN_HANDLE_NONE;
bool wifi_initialised = false;
bool wifi_connected = false;    
bool internet_connected = false;
uint8_t isr_counter =0;

//Global Variables to Store the SSID and Password
char connected_ssid[32] = "ssid";     // Max SSID length is 32 + 1 for null
char connected_password[32] = "password"; // Max password length is 64 + 1 for null
bool temporarywifiInitialisedCalled = true;
uint8_t indicateToBLEScanDone = 0;

//Flags to access the Authentication 
uint8_t offlineAuthenticationSuccess;
uint8_t remoteStartStatusFromOCPPServer;
uint8_t authorizeConfirmationAcceptedFromOCPPServer;
uint8_t chargingSessionTerminated;
uint8_t rfid_swipe_count_core0;

//++++++++ Declaration Of Variables for CAN Communication ++++++++++
LLC_Data_t Data_Sensed_LLC;  //This takes data from LLC and Stores it in this structure
LLC_Data_t Data_Sensed_LLC_IPC; //This takes data from LLC and Stores it in this structure for IPC Communication
LLC_Data_t Data_Sensed_LLC_Core0; //This takes data from LLC and Stores it in this structure for Core 1 IPC Communication

uint8_t rfid_swipe_count_ipc;
bool rfidTagConfiguration1ON = false;
bool rfidTagConfiguration2ON = false;

//We have initialized the structure with some Dummy Values
firstTimeData_t firstTimeConfigData = {
    .deviceType = TYPE2AC,
    .num_connector = 2,
    .connector_types = {6, 6},  
    .noOfPhases = SINGLE_PHASE_AC,
    .noOfPCM = 0,
    .dynamicPowerSharing = DISABLED,
    .ftcSettingFlagDone = 0,
    .serialNumber = "ZT-Ph1T2AC"
};

securityConfig_t securitySetting = {
    .chargerMode = OFFLINE,
    .ftuMode = ENABLED,
    .offline_pin = "486486"
};

connectionConfiguration_t connectionConfiguration = {
    .url_str = "192.168.***.***",
    .host_str = "ocpp.zenergize.data.com",
    .port_str = "300",
    .ocpp_security = 0,
    .ocpp_version = 1
};

chargerConfiguration_t chargerConfiguration = {
    .authenticationFlag = 0
};

chargerConfiguration_t chargerConfigurationIPC;
chargerConfiguration_t chargerConfigurationCore1;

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
    .gunACurrent = "23.3",
    .gunBCurrent = "34",
};

bool determine_fault(const LLC_Data_t *s, uint32_t delta_ms, faultDescriptionEnum *reason);
bool determine_unavailability(bool availabilitySetByServer,   // 1 = available, 0 = unavailable
                              bool isOnlineMode,              // true = online, false = offline
                              bool localListPresent,          // 1 = present, 0 = absent
                              bool internetConnected,         // (can be extended later)
                              bool websocketConnected,        // 1 = connected, 0 = not connected
                              unavail_reason_t *reason);
bool determine_authentication_status(uint32_t delta_ms) ;
connector_status_t compute_connector_status(cpStateEnum cp,
                                            bool auth,
                                            bool unavailable,
                                            bool fault,
                                            connector_status_t prev);

void config_rfid_system(const char *rfidTag, int swipeCount);

// --------------- Static Inline Functions to Check certain conditions -----------------
static inline bool is_grid_voltage_out_of_range(float v) {
    return (v < GRID_VOLTAGE_MIN || v > GRID_VOLTAGE_MAX);
}

static inline bool is_grid_current_out_of_range(float i) {
    return (i > GRID_CURRENT_MAX);
}

static inline bool is_ne_voltage_out_of_range(float v) {
    return (v > NE_VOLTAGE_MAX);
}

static inline bool is_rcmu_current_out_of_range(float i) {
    return (i > RCMU_CURRENT_MAX);
}

// EVSE Ready check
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
    // Counter for number of notifications received

    static connector_status_t prev_status = AVAILABLE;
    connector_status_t new_status = AVAILABLE;
    bool auth = false, unavail = false, fault = false;
    unavail_reason_t unavailReason = UNAV_NONE;
    faultDescriptionEnum faultReason = NO_FAULT;

    while (1) 
    {
        // Block until ISR sends notification
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        //Mutex to take data from IPC into the main task
        if(xSemaphoreTake(mutex_handle, pdMS_TO_TICKS(0)) == pdTRUE) {
            // ---- Critical Section ----
            memcpy(&Data_Sensed_LLC_Core0, &Data_Sensed_LLC_IPC, sizeof(Data_Sensed_LLC_IPC));
            memcpy(&chargerConfigurationIPC, &chargerConfiguration, sizeof(chargerConfigurationIPC));
            memcpy(rfid_data.rfid_tag[0], rfid_ipc.rfid_tag[0], sizeof(rfid_data.rfid_tag[0]));
            memcpy(rfid_data.rfid_tag[1], rfid_ipc.rfid_tag[1], sizeof(rfid_data.rfid_tag[1]));
            rfid_swipe_count_core0 = rfid_swipe_count_ipc;
            // ---- End Critical Section ----
            xSemaphoreGive(mutex_handle);
        }else {
           ESP_LOGE("MUTEX", "Timeout: Couldn't take mutex for IPC copy Inside Main Task");
        }

        //RFID Configuration Logic Goes here 
        if(rfidTagConfiguration1ON && strcmp(rfid_data.rfid_tag[0],"") != 0 && rfid_swipe_count_core0 == 1)
        {
            ESP_LOGW("Main","The value in Local Core 0 RFID is %s",rfid_data.rfid_tag[0]);
            ESP_LOGW("Main","The value in Local Core 0 Swipe Count is %d",rfid_swipe_count_core0);
            config_rfid_system(rfid_data.rfid_tag[0],rfid_swipe_count_core0);

            uint8_t saved = save_rfid_to_nvs(0); 
            if (saved) {
                    ESP_LOGI("APP", "RFID[0] save success");
                } else {
                    ESP_LOGE("APP", "RFID[0] save failed");
                }
            strcpy(rfid_data.rfid_tag[0], "");
            rfidTagConfiguration1ON = false;
        }
        else if(rfidTagConfiguration2ON && strcmp(rfid_data.rfid_tag[1],"") != 0 && rfid_swipe_count_core0 == 2)
        {
            ESP_LOGW("Main","The value in Local Core 0 RFID is %s",rfid_data.rfid_tag[1]);
            ESP_LOGW("Main","The value in Local Core 0 Swipe Count is %d",rfid_swipe_count_core0);
            config_rfid_system(rfid_data.rfid_tag[1],rfid_swipe_count_core0);

            uint8_t saved = save_rfid_to_nvs(1);   // ✅ save only index 1
                if (saved) {
                    ESP_LOGI("APP", "RFID[1] save success");
                } else {
                    ESP_LOGE("APP", "RFID[1] save failed");
                }
            strcpy(rfid_data.rfid_tag[1], "");
            rfid_swipe_count_core0 = 0;
            rfidTagConfiguration2ON = false;
        }
        // +++++++++++++++++++++++++++++++++++++++++++++

        //Logic For Intelligence goes here 
        uint32_t delta_ms = 100;  // since main_task is periodic at 100ms

        // Step 1: Authentication
        auth = determine_authentication_status(delta_ms);
        // ESP_LOGI("AUTH", "\033[1;%dm auth = %s \033[0m", 
        //  auth ? 32 : 31,   // 32=green if true, 31=red if false
        //  auth ? "true" : "false");
        // Step 2: Unavailability
        unavail = determine_unavailability(0,1,1,1,1,&unavailReason);

        // Step 3: Faults
        fault  = determine_fault(&Data_Sensed_LLC_Core0, delta_ms, &faultReason);

        // Step 4: Compute connector status
        new_status = compute_connector_status(Data_Sensed_LLC_Core0.cp_state,
                                              auth, unavail, fault,
                                              prev_status);
        
        // Step 5: Send status update if changed
        if (new_status != prev_status)
            prev_status = new_status;

        if (securitySetting.chargerMode == ONLINE) {
            //Send this to OCPP Controller 
            if(is_evse_ready(&Data_Sensed_LLC_Core0))
            {
                ESP_LOGI("EVSE", "EVSE is READY");
                chargerConfiguration.evse_state = 1;
            }
            else{
                //ESP_LOGW("EVSE", "EVSE NOT READY - waiting for safe conditions");
                chargerConfiguration.evse_state = 0; 
            }
        }

        else if(securitySetting.chargerMode == OFFLINE){
            //Handle Offline Mode Logic Here
            if(is_evse_ready(&Data_Sensed_LLC_Core0)){
                ESP_LOGI("EVSE", "EVSE is READY");
                chargerConfiguration.evse_state = 1;
            }
            else{
                //ESP_LOGW("EVSE", "EVSE NOT READY - waiting for safe conditions");   
                chargerConfiguration.evse_state = 0;
            }
        }

        if(indicateToBLEScanDone){
            ESP_LOGD("Wifi-Dhruv","Value of s_reads_remaining %d",numberOfAccessPoints);
            indicate_scan_count(numberOfAccessPoints);  // [0x01, count]
            indicateToBLEScanDone = 0;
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
    gpio_set_level(CS_GUNA_LED, 0);  // Set LED ON initially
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


// ---------- minimal helper implementations (illustrative) ----------
connector_status_t compute_connector_status(cpStateEnum cp,
                                            bool auth,
                                            bool unavailable,
                                            bool fault,
                                            connector_status_t prev)
{
    // ---------- 1. Faulted ----------
    if (fault) {
        return FAULTED;   // Faulty
        gpio_set_level(EMERGENCY_STOP_PRESS,0);
    }

    // ---------- 2. Unavailable ----------
    else if (unavailable) {
        return UNAVAILABLE;   // Connector unavailable
    }

    // ---------- 3. Available ----------
    // NOT_FAULTY && CONNECTOR_AVAILABLE && USER_NOT_AUTHENTICATED 
    // && cpState == A 
    // && (prev == Finishing || prev == Preparing || prev == Faulted || prev == Unavailable)
    else if (!auth &&
             cp == CP_STATE_A &&
             (prev == FINISHING || prev == PREPARING || prev == FAULTED || prev == UNAVAILABLE))
    {
        return AVAILABLE;
    }

    // ---------- 4. Preparing ----------
    // NOT_FAULTY && CONNECTOR_AVAILABLE && 
    // (USER_AUTHENTICATED || cp == B || cp == C || cp == D) 
    // && (prev == Available)
    else if ((auth || cp == CP_STATE_B || cp == CP_STATE_C || cp == CP_STATE_D) &&
             prev == AVAILABLE)
    {
        return PREPARING;
    }

    // ---------- 5. Charging ----------
    // NOT_FAULTY && CONNECTOR_AVAILABLE &&
    // (USER_AUTHENTICATED && (cp == C || cp == D)) &&
    // (prev == Preparing) &&
    // (one of the phase currents exceeds 2A rms)
    else {

        bool any_phase_over_2A = false;
        switch (firstTimeConfigData.noOfPhases) {
            case SINGLE_PHASE_AC:
                if (Data_Sensed_LLC_Core0.phaseA_current > 2.0f) any_phase_over_2A = true;
                break;
            case THREE_PHASE_AC:
                if (Data_Sensed_LLC_Core0.phaseA_current > 2.0f) any_phase_over_2A = true;
                if (Data_Sensed_LLC_Core0.phaseB_current > 2.0f) any_phase_over_2A = true;
                if (Data_Sensed_LLC_Core0.phaseC_current > 2.0f) any_phase_over_2A = true;
                break;

            default:
                if (Data_Sensed_LLC_Core0.phaseA_current > 2.0f) any_phase_over_2A = true;
                break;
        }

        if ((auth && (cp == CP_STATE_C || cp == CP_STATE_D)) &&
            prev == PREPARING &&
            any_phase_over_2A)
        {
            // gpio_set_level(CS_GUNA_LED, toggle_state);
            // gpio_set_level(CS_GUNB_LED, toggle_state);
            return CHARGING;
        }

        // ---------- 6. Finishing ----------
        // connectorStatus == Charging && NOT_FAULTY && CONNECTOR_AVAILABLE &&
        // USER_NOT_AUTHENTICATED && (prev == Charging)
        else if (!auth && prev == CHARGING) {
            return FINISHING;
        }
    }

    // ---------- 7. Default ----------
    return prev;
}

bool determine_authentication_status(uint32_t delta_ms) 
{

    // ---------- Step 1: Derived flags ----------

    /*
    bool userRFIDMatchSuccess = (userRFID && 
                                ((strcmp(userRFID, rfidA) == 0) || (strcmp(userRFID, rfidB) == 0)));

    bool RFIDAuthenticationSuccessful = (rfidSwipeStatus == 1 && userRFIDMatchSuccess);

    bool OTPAuthenticationSuccessful = (offlinePinFromUser && offlinePin &&
                                        strcmp(offlinePinFromUser, offlinePin) == 0);

    bool offlineAuthenticationSuccess = RFIDAuthenticationSuccessful || OTPAuthenticationSuccessful;

    bool chargingSessionTerminated = (localGracefulTerminationByUser ||
                                      localGracefulTerminationByEV ||
                                      faultyTermination (EM Stop)||
                                      remoteStopFromOCPPServer);
    */

   // ---------- Step 2: Authentication ON conditions ----------
    if (securitySetting.chargerMode == OFFLINE && securitySetting.ftuMode == ENABLED) {
        //ESP_LOGI("Auth-Status","The Authentication Status is 1");
        return 1;   // Authentication 1 in FTU Mode 
    }
    else if (securitySetting.chargerMode == OFFLINE && securitySetting.ftuMode == DISABLED && offlineAuthenticationSuccess) {
        return 1;   // Authentication 1 Offline authenticated mode (RFID or OTP success)
    }
    else if (securitySetting.chargerMode == ONLINE &&
             (remoteStartStatusFromOCPPServer || authorizeConfirmationAcceptedFromOCPPServer)) {
        return 1;   // Online authenticated (via OCPP)
    }

    // ---------- Step 3: Authentication OFF conditions ----------
    if ((securitySetting.chargerMode == OFFLINE || securitySetting.chargerMode == ONLINE) &&
        chargingSessionTerminated) {
        return 0;  // Authentication 0 
    }

    // ---------- Step 4: Default ----------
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

    if (securitySetting.chargerMode == ONLINE) {
        // Case 1: Online + no websocket + no local cache
        if (!websocketConnected && !localListPresent) {
            *reason = UNAV_NO_WS_NO_LOCAL;
            return false;  // unavailable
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

bool determine_fault(const LLC_Data_t *s, uint32_t delta_ms, faultDescriptionEnum *reason) {
    // --- Persistent counters (static ensures they survive across function calls) ---
    static uint32_t cpE_ms = 0;           // How long CP has been in state E
    static uint32_t gridV_ms[3] = {0};    // Duration of grid voltage fault per phase
    static uint32_t gridI_ms[3] = {0};    // Duration of grid current fault per phase
    static uint32_t NE_v_ms = 0;          // Duration of neutral-to-earth voltage fault
    static uint32_t RCMU_i_ms = 0;        // Duration of residual current fault
    static uint32_t charging_cp_a_ms = 0; // Duration of charging with CP=A (invalid)

    // --- 1. CP = E fault detection ---
    // If control pilot is stuck at state E, accumulate time.
    if (s->cp_state == CP_STATE_E) cpE_ms += delta_ms;
    else cpE_ms = 0;

    // If CP=E persists longer than allowed, raise fault.
    if (cpE_ms >= CP_E_FAULT_MS) { 
        *reason = FAULT_CP_E; 
        return true; 
    }

    // --- 2. Grid voltage monitoring ---
    // Check each phase voltage (L1, L2, L3) for out-of-range condition.
    float voltages[3] = { s->phaseA_voltage, s->phaseB_voltage, s->phaseC_voltage };
    for (int i = 0; i < 3; i++) {
        if (is_grid_voltage_out_of_range(voltages[i]))
            gridV_ms[i] += delta_ms; // Count fault time if out-of-range
        else
            gridV_ms[i] = 0; // Reset if back in range

        // If any phase voltage fault persists beyond threshold, raise fault.
        if (gridV_ms[i] >= GRID_V_FAULT_MS) { 
            *reason = FAULT_GRID_V; 
            return true; 
        }
    }

    // --- 3. Grid current monitoring ---
    // Same logic as voltage, but for currents.
    float currents[3] = { s->phaseA_current, s->phaseB_current, s->phaseC_current };
    for (int i = 0; i < 3; i++) {
        if (is_grid_current_out_of_range(currents[i]))
            gridI_ms[i] += delta_ms; // Accumulate time in fault
        else
            gridI_ms[i] = 0; // Reset if normal

        if (gridI_ms[i] >= GRID_I_FAULT_MS) { 
            *reason = FAULT_GRID_I; 
            return true; 
        }
    }

    // --- 4. Neutral-to-Earth voltage monitoring ---
    if (is_ne_voltage_out_of_range(s->ne_voltage))
        NE_v_ms += delta_ms;
    else
        NE_v_ms = 0;

    if (NE_v_ms >= NE_V_FAULT_MS) { 
        *reason = FAULT_NE_V; 
        return true; 
    }

    // --- 5. RCMU (Residual Current Monitoring Unit) check ---
    // Detect earth leakage currents
    if (is_rcmu_current_out_of_range(s->rcmu))
        RCMU_i_ms += delta_ms;
    else
        RCMU_i_ms = 0;

    if (RCMU_i_ms >= RCMU_I_FAULT_MS) { 
        *reason = FAULT_RCMU_I; 
        return true; 
    }

    // --- 6. Invalid charging condition ---
    // If system says "charging" but CP reports state A (vehicle not connected),
    // accumulate error time.
    if (s->connector_state == CHARGING && s->cp_state == CP_STATE_A)
        charging_cp_a_ms += delta_ms;
    else
        charging_cp_a_ms = 0;

    if (charging_cp_a_ms >= CHARGING_CP_A_MS) { 
        *reason = FAULT_CP_E; // Could also be a dedicated "FAULT_CHARGING_CP_A"
        return true; 
    }  

    // --- 8. No fault detected ---
    *reason = NO_FAULT;
    return false;
}

void config_rfid_system(const char *rfidTag,int swipeCount)
{
    if(swipeCount == 1)
        send_rfid_setting_notification(rfid_data.rfid_tag[0],conn_handle,notify_rfid_setting_handle,RFID_SET,1,swipeCount);
    else if(swipeCount == 2)
        send_rfid_setting_notification(rfid_data.rfid_tag[1],conn_handle,notify_rfid_setting_handle,RFID_SET,1,swipeCount);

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

        // securitySetting.chargerMode = ONLINE;
        // if(securitySetting.chargerMode == ONLINE) {
        //     ESP_LOGI("MODE", "Operating in ONLINE mode");
            
        //     // if(load_wifi_credentials_nvs(connected_ssid, sizeof(connected_ssid), connected_password, sizeof(connected_password)) == ESP_OK) {
        //     //     ESP_LOGI("WiFi", "SSID: %s", connected_ssid);
        //     //     ESP_LOGI("WiFi", "Password: %s", connected_password);
        //     // } else {
        //     //     ESP_LOGW("WiFi", "No credentials found in NVS");
        //     // }

            // if(wifi_storage_load_current(SSID,Password))
            // {
            //     strcpy(SSID,connected_ssid);
            //     strcpy(Password,connected_password);
            //     ESP_LOGI("WiFi", "SSID: %s", SSID);
            //     ESP_LOGI("WiFi", "Password: %s", Password);
            // }


        //     //Copying the String of Default Values here  
        //     strcpy(SSID,connected_ssid);
        //     strcpy(Password,connected_password);
            
        //     // Bring up Wi-Fi plumbing (NVS, netif, events, driver)
        //     wifi_task_init();
        //     // Start the 1 Hz WiFi_Task on core 0 (priority 4)
        //     wifi_task_start();

        //     //Initialize the UART for OCPP Communication   

        // }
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

        if(securitySetting.chargerMode == ONLINE) {
            ESP_LOGI("MODE", "Operating in ONLINE mode");
            
            // if(load_wifi_credentials_nvs(connected_ssid, sizeof(connected_ssid), connected_password, sizeof(connected_password)) == ESP_OK) {
            //     ESP_LOGI("WiFi", "SSID: %s", connected_ssid);
            //     ESP_LOGI("WiFi", "Password: %s", connected_password);
            // } else {
            //     ESP_LOGW("WiFi", "No credentials found in NVS");
            // }

            if(wifi_storage_load_current(connected_ssid,connected_password))
            {
                strcpy(SSID,connected_ssid);
                strcpy(Password,connected_password);
                ESP_LOGI("WiFi", "SSID: %s", SSID);
                ESP_LOGI("WiFi", "Password: %s", Password);
            }
            //Copying the String of Default Values here  
            strcpy(SSID,connected_ssid);
            strcpy(Password,connected_password);
            
            // Bring up Wi-Fi plumbing (NVS, netif, events, driver)
            wifi_task_init();
            // Start the 1 Hz WiFi_Task on core 0 (priority 4)
            wifi_task_start();

            ble_wifi_bridge_init();
            //Initialize the UART for OCPP Communication   

        }
        else if(securitySetting.chargerMode == OFFLINE){
            ESP_LOGI("MODE", "Operating in OFFLINE mode");
            if(securitySetting.ftuMode == ENABLED) {
                ESP_LOGI("MODE", "FTU Mode is ENABLED");
            } else {
                ESP_LOGI("MODE", "FTU Mode is DISABLED, Hence we need authentication Mode");
            }
        }

        // ✅ CAN setup (communication with LLC, MCU, etc.)
        twai_setup();

        // ✅ Initialize GPIO pin(s) used for toggling (Emergency Stop, LEDs)
        gpio_init();

        //UART Initialization for OCPP Communication & RFID Communication
        init_uart(EM18_UART_PORT, EM18_UART_TXD, EM18_UART_RXD, 9600); // RFID UART

        //Create a mutex for LLC Data IPC
        mutex_handle = xSemaphoreCreateMutex();
        if (mutex_handle == NULL) {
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

    }

}
