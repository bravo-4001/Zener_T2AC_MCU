#include "ocppUart.h"
#include "../../main/main.h"

/* Transmission related variables*/
char msg[300];
char last_msg[300];
uint8_t message_connector = 0;
uint8_t remoteStartConnector = 0;
uint8_t remoteStopConnector = 0;
uint8_t startTranConnector = 0;
uint8_t meterValueConnector = 0;
uint8_t authConnectorId = 0;

bool urlRequestReceived = false;
bool statusRequestReceived = false;

int message_length = 0;

MsgProcessed msgProcessed={
    .conf = 1,
    .req = 1,
    .data = 1,
    .uart = 1,
};

OCPPControllerData ocpp_data = {
    .version[0] = NOT_SET,
    .ocppChargerPowerLimit = 1000000.0,
    .ocppGunACurrentLimit = 1000.0,
    .ocppGunAPowerLimit = 1000000.0,
    .ocppInternetConnected = false,
    .ocppWebsocketConnected = false,
    .bootNotificationReceived = false,
    .localListpresent = false,
    .remoteStartStatusFromOCPPServerConn1 = false,
    .remoteStopStatusFromOCPPServerConn1 = false,
    .authorizedOCPPServerConn1 = false,
    .ocppConnectorId = 1,
    .startTransactionValueSentToOCPP = false
};

void extractData(const char *data, int numArgs, ...) {
    // ESP_LOGI(MCU_COMM_TAG, "extract data %s", data);
    va_list args;
    va_start(args, numArgs);

    // Array to store argument pointers
    char *vals[14] = {NULL};

    // Fetch the arguments and store in the vals array
    for (int i = 0; i < numArgs && i < 14; i++) {
        vals[i] = va_arg(args, char *);
        if (vals[i]) {
            vals[i][0] = '\0';  // Initialize non-NULL strings
        }
    }

    va_end(args);

    int j = 0, k = 0, breakString = 0;

    // Process the data string and populate the values
    while (data[j] != '\0') {
        if (breakString < 14 && vals[breakString] != NULL) {
            if (data[j] == ',' || data[j] == '\0') {
                vals[breakString][k] = '\0';  // Terminate the current string
                breakString++;
                k = 0;
            } else {
                vals[breakString][k++] = data[j];  // Add char to the string
            }
        }
        j++;
    }

    // Handle the last value if needed
    if (breakString < 14 && vals[breakString] != NULL) {
        vals[breakString][k] = '\0';
    }
}

void parse_uart_message(const uint8_t *uart_data, size_t data_length, char *message_name, char *data) {
    msgProcessed.uart = 0;
    uint8_t messageIndex = 0;
    uint8_t dataIndex = 0;
    uint8_t msgRx = 1;
    uint8_t dataRx = 0;
    for(uint16_t i=0; i<data_length; i++){
        if(msgRx){
            if(uart_data[i] == ':'){
                message_name[messageIndex] = 0;
                msgRx = 0;
                dataRx =1;
            }
            else
                message_name[messageIndex++] = uart_data[i];
        }
        else if(dataRx){
            if(uart_data[i] == '\r'){
                data[dataIndex] = 0;
                dataRx =0;
            }
            else
                data[dataIndex++] = uart_data[i];
        }
    }
    msgProcessed.uart = 1;
}

static void ocppUartCommTask(void *pvParameters) {
    uint8_t UART2_data[128];
    char Data[110];
    char MessageName[30];
    msg[0] = 0;
    last_msg[0] = 0;
    ESP_LOGI("OCPP","Task Creation of OCPP");
    while (true) {
        // UART reception and processing logic
        int length = 0;
        uart_get_buffered_data_len(UART_NUM_2, (size_t*)&length);   //Get the Number of bytes in the buffer
        if (length > 0) {
            const int rxBytes = uart_read_bytes(UART_NUM_2, UART2_data, sizeof(UART2_data) - 1, 200 / portTICK_PERIOD_MS); //200ms Waiting time
            if (rxBytes > 0) {
                UART2_data[rxBytes] = 0;
                if(msgProcessed.uart){
                    parse_uart_message(UART2_data, rxBytes, MessageName, Data);
                    ESP_LOGI(MCU_COMM_TAG, "\n\033[38;2;255;105;180m Recv from LCU --> Message Name: '%s', Data: '%s'\033[0m", MessageName, Data);
                }
                            
                if(!strcmp(Data,"OK") || !strcmp(Data,"OK,1") || !strcmp(Data,"OK,2") || !strcmp(Data,"OK,0")){
                    if(msgProcessed.conf)
                        process_uart_confirmation_msg(Data, MessageName);
                }
                else if (strcmp(Data, "") == 0 || ((strcmp(Data, "1") == 0 || strcmp(Data, "2") == 0) && (strcmp(MessageName, "MeterValues") == 0 || strcmp(MessageName, "StartTransaction") == 0 || (strcmp(MessageName, "ChangeAvailability") == 0 && ((strcmp(Data, "1") == 0) || (strcmp(Data, "2") == 0))) || strcmp(MessageName, "StatusNotification") == 0)))
                {
                    if(msgProcessed.req)
                        process_uart_req_msg(Data, MessageName);
                }
                else{
                    if(msgProcessed.data)
                        process_uart_data_msg(Data, MessageName);
                }
            }
        }

        // UART transmission
        ocpp_uart_transmission();

        vTaskDelay(pdMS_TO_TICKS(250)); // Adjust the delay as needed
    }
}

void initOcppUartAndCreateTask(void) {
    const uart_config_t uart_config = {
        .baud_rate = 9600,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
    };
    // We won't use a buffer for sending data.
    uart_driver_install(UART_NUM_2, 1024, 0, 0, NULL, 0);
    uart_param_config(UART_NUM_2, &uart_config);
    uart_set_pin(UART_NUM_2, OCPP_UART_TXD, OCPP_UART_RXD, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);

    xTaskCreatePinnedToCore(ocppUartCommTask, "ocppUartCommTask", 4096, NULL, 4, &ocpp_task_handle, 0);
}