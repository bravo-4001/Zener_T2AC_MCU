/*RFID swipe count -> This is initialized as 0. 
After the first swipe, this becomes 1 and after 
the second swipe, this becomes 2. 
Swipe count will be cleared to zero either at the 
end of the charging session OR after the 
configuration of two RFID tags. */

/*If the RFID swipe count is 0 and RFID tag is 
detected, then write this to RFIDTag1 and 
increment RFID swipe count to 1.*/

/*If the RFID swipe count is 1 and the RFID tag is
detected, then write this to RFIDTag2 and 
increment RFID swipe count to 2.*/

/*If the RFID swipe count is 2  and the RFID tag is 
detected, then DO NOTHING. Just ignore the swipe.*/



#include "rfidUART.h"
#include "../../main/main.h"

static const char *TAG = "RFID";
uint8_t rfid_swipe_count = 0; // Counter for RFID swipes
char rfid_tag1[15] = {0};// Array to store first RFID tag
char rfid_tag2[15] = {0};// Array to store second RFID tag

void init_uart(uart_port_t uart_num, int tx_pin, int rx_pin, int baud_rate)
{
    uart_config_t uart_config = {
        .baud_rate = baud_rate,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
    };

    // Configure UART parameters
    ESP_ERROR_CHECK(uart_param_config(uart_num, &uart_config));

    // Set UART pins
    ESP_ERROR_CHECK(uart_set_pin(uart_num, tx_pin, rx_pin,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    // Install UART driver with no RX buffer (0) and no event queue
    ESP_ERROR_CHECK(uart_driver_install(uart_num, 256, 0, 10, NULL, 0));
    ESP_LOGI("UART", "UART%d initialized on TX=%d, RX=%d at %d baud",
             uart_num, tx_pin, rx_pin, baud_rate);
}

void uart_rfid_rx_task(void *pvParameters){
    static const char *RFID_RX_TASK_TAG = "uart_rfid_rx_task";
    esp_log_level_set(RFID_RX_TASK_TAG, ESP_LOG_INFO);
    uint8_t UART1_data[20]; // Buffer to store received data
    while(true){
        int length = 0;
        //Mutex for exchanging RFID count 
        if(xSemaphoreTake(rfid_handle, pdMS_TO_TICKS(0)) == pdTRUE) {
            //---------- Critical Section ----------------
            memcpy(rfid_ipc.rfid_tag[0], rfid_tag1, sizeof(rfid_ipc.rfid_tag[0])); 
            memcpy(rfid_ipc.rfid_tag[1], rfid_tag2, sizeof(rfid_ipc.rfid_tag[1])); 
            rfidActiveCore1 = rfidActiveIPC;
            rfid_swipe_count_ipc = rfid_swipe_count;
            resetRFIDSwipeCountCore1 = resetRFIDSwipeCountIPC;
            rfidTag0ReceivedCore1 = rfidTag0ReceivedIPC;
            decrementRFIDswipecountCore1 = decrementRFIDswipecountIPC;
            if(decrementRFIDswipecountCore1 == true)
                rfid_swipe_count = 1;

            if(rfidTag0ReceivedCore1 == true){
                memset(rfid_tag1, 0, sizeof(rfid_tag1)); 
            }
            rfidTag1ReceivedCore1 = rfidTag1ReceivedIPC;
            
            if(rfidTag1ReceivedCore1 == true){
                memset(rfid_tag2, 0, sizeof(rfid_tag2)); 
            }
            
            if(resetRFIDSwipeCountCore1 == true){
                ESP_LOGW("RFID", "Reset Received from CORE 0");
                memset(rfid_tag1, 0, sizeof(rfid_tag1));
                memset(rfid_tag1, 0, sizeof(rfid_tag1));
                rfid_swipe_count = 0;
            }
            
            //mutex changes 
            if(rfidActiveCore1 == ACTIVE_WITH_CONFIGURATION_1 || rfidActiveCore1 == ACTIVE_WITH_CONFIGURATION_2)
            {
                if(rfid_swipe_count == 1){
                    ESP_LOGW("RFID", "Resetting RFID SWIPE COUNT due to Configuration");
                    rfid_swipe_count = 0;
                }
            }
            // else if(rfidActiveCore1 == ACTIVE_WITH_CONNECTOR_STATUS){
            //     if(rfid_swipe_count == 2){
            //         ESP_LOGW("RFID", "Resetting RFID SWIPE COUNT due to count 2 Detected");
            //         rfid_swipe_count = 0;
            //     }
            // }

            // ---- End Critical Section ----
            xSemaphoreGive(rfid_handle);
        } else {
            ESP_LOGW("MUTEX", "Timeout: Couldn't take mutex for IPC copy inside RFID task");
        }
        

        uart_get_buffered_data_len(EM18_UART_PORT, (size_t*)&length);
        if (length > 4 && length <= 14) {
            const int rxBytes = uart_read_bytes(EM18_UART_PORT, UART1_data, sizeof(UART1_data) - 1, pdMS_TO_TICKS(100));
            if (rxBytes >= 4 && rxBytes <= 14) {
                UART1_data[rxBytes] = '\0'; // Null-terminate the string
                ESP_LOGI(RFID_RX_TASK_TAG, "Received %d bytes: '%s'", rxBytes, UART1_data);
                ESP_LOGI("RFID","the value of rfidActive uart %u",rfidActiveCore1);

            if(rfidActiveCore1 == ACTIVE_WITH_CONNECTOR_STATUS)
            {
                // Process the received RFID tag
                if (rfid_swipe_count == 0) {
                    strcpy(rfid_tag1, (char*)UART1_data);
                    rfid_swipe_count = 1;
                    ESP_LOGI(TAG, "\033[0;34mRfid Swipe Count value %d\033[0m", rfid_swipe_count);
                    ESP_LOGI(TAG, "\033[0;34mIn ACTIVE_WITH_CONNECTOR_STATUS RFID Tag 1 set to: %s\033[0m", rfid_tag1);
                } 
                else if (rfid_swipe_count == 1) {
                    strcpy(rfid_tag2, (char*)UART1_data);
                    rfid_swipe_count = 2;
                    ESP_LOGI(TAG, "Rfid Swipe Count value %d",rfid_swipe_count);
                    ESP_LOGI(TAG, "\033[0;34mIn ACTIVE_WITH_CONNECTOR_STATUS RFID Tag 2 set to: %s\033[0m", rfid_tag2);
                }
                else {
                    ESP_LOGI(TAG, "RFID swipe ignored. Both tags already set.");
                }
            }
            else if(rfidActiveCore1 == ACTIVE_WITH_CONFIGURATION_1)
            {
                // Process the received RFID tag
                if (rfid_swipe_count == 0) {
                    strcpy(rfid_tag1, (char*)UART1_data);
                    rfid_swipe_count = 1;
                    ESP_LOGI(TAG, "RFID Tag 1 set to: %s", rfid_tag1);
                } 
            }
            else if(rfidActiveCore1 == ACTIVE_WITH_CONFIGURATION_2)
            {
                // Process the received RFID tag
                if (rfid_swipe_count == 0) {
                    strcpy(rfid_tag2, (char*)UART1_data);
                    rfid_swipe_count = 1;
                    ESP_LOGI(TAG, "RFID Tag 2 set to: %s", rfid_tag2);
                } 
            }
        }
     }
        //ESP_LOGI("RFID","RFID_SWIPE_COUNT is %d",rfid_swipe_count);
        vTaskDelay(200); // Delay to prevent task hogging CPU
    }
}


