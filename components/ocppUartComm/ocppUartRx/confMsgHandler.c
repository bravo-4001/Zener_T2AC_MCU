#include "../ocppUart.h"
#include "../../main/main.h"

typedef enum{
    CONF_UNKNOWN = 0,
    CONF_STATUSNOTIFICATION,
    CONF_AUTHORIZE,
    CONF_METERVALUE,
    CONF_JAP,
    CONF_URL,
    CONF_RESET
}ConfMessageType;

ConfMessageType extractConfirmationMessage(const char *MessageName) {
    if (!strcmp(MessageName, "StatusNotification"))
        return CONF_STATUSNOTIFICATION;
    else if(!strcmp(MessageName, "MeterValues"))
        return CONF_METERVALUE;
    else if(!strcmp(MessageName, "URL"))
        return CONF_URL;
    else if(!strcmp(MessageName, "Authorize"))
        return CONF_URL;
    else if(!strcmp(MessageName, "JAP"))
        return CONF_JAP;
    else if(!strcmp(MessageName, "URL"))
        return CONF_URL;
    else if(!strcmp(MessageName, "Reset"))
        return CONF_RESET;
    else 
        return CONF_UNKNOWN;  // Return unknown if no match is found
}

void process_uart_confirmation_msg(const char *Data, const char *MessageName) {
    msgProcessed.conf = 0;
    ConfMessageType message = extractConfirmationMessage(MessageName);
    if (message == CONF_UNKNOWN) {
        // Handle unknown message case
        ESP_LOGE(MCU_COMM_TAG,"Unknown confirmation message received: %s\n", MessageName);
        msgProcessed.conf = 1;
        return;
    }

    switch (message) {
        
        case CONF_STATUSNOTIFICATION:
            // Process Status Notification confirmation
            ESP_LOGI(MCU_COMM_TAG, "Processing Status Notification confirmation: %s", Data);
            data.statusNotification_1 = 0;
            ESP_LOGW(MCU_COMM_TAG, "Set this Flag to %d", data.statusNotification_1);
            break;

        case CONF_METERVALUE:
            // Process Meter Value
            ESP_LOGI(MCU_COMM_TAG, "Processing Meter Value confirmation: %s", Data);
            break;
        
        case CONF_AUTHORIZE:
            // Process Authorize
            ESP_LOGI(MCU_COMM_TAG, "Processing Authorize confirmation: %s", Data);
            data.authorize = 0;
            break;
        
        case CONF_JAP:
            // Process JAP Conf
            ESP_LOGI(MCU_COMM_TAG, "Processing JAP confirmation: %s", Data);
            break;

        case CONF_URL:
            // Process JAP Conf
            ESP_LOGI(MCU_COMM_TAG, "Processing URL confirmation: %s", Data);
            data.url = 0;   //Making the Flag Zero when confirmation is received 
            break;

        case CONF_RESET:
            // Process RESET Conf
            ESP_LOGI(MCU_COMM_TAG, "Processing RESET confirmation: %s", Data);
            data.reset = 0;
            break;

        default:
            // Handle any unrecognized cases (this should never be hit with proper enum definition)
            ESP_LOGI(MCU_COMM_TAG, "Unrecognized confirmation message: %s", Data);
            break;
    }
    msgProcessed.conf = 1;
}