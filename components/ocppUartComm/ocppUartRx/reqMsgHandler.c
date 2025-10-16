#include "../ocppUart.h"
#include "../../main/main.h"

typedef enum {
    REQ_UNKNOWN=0,
    REQ_PROJECT,
    REQ_NOC,
    REQ_BOOTNOTIFICATION,
    REQ_STATUSNOTIFICATION,
    REQ_CHANGEAVAILABILITY,
    REQ_URL,
    REQ_DEFAULTNETWORK,
    REQ_DATETIME,
    //Charging Session
    REQ_STARTTRANSACTION,
    REQ_METERVALUES,
    REQ_OCPP,
    REQ_CONNECTION_TIMEOUT
} ReqMessageType;

ReqMessageType extractReqMessage(const char *MessageName) {
    if(strcmp(MessageName, "Project") == 0)
        return REQ_PROJECT;  //1
    else if(strcmp(MessageName, "NOC") == 0)
        return REQ_NOC;  //2
    else if(strcmp(MessageName, "BootNotification") == 0)
        return REQ_BOOTNOTIFICATION; //3
    else if(strcmp(MessageName,"StatusNotification") == 0)
        return REQ_STATUSNOTIFICATION; //4
    else if(strcmp(MessageName,"ChangeAvailability") == 0)
        return REQ_CHANGEAVAILABILITY;  //5
    else if(strcmp(MessageName,"URL") == 0)
        return REQ_URL; //6
    else if(strcmp(MessageName,"DefaultNetwork") == 0)
        return REQ_DEFAULTNETWORK;  //7
    else if(strcmp(MessageName,"DateTime") == 0)
        return REQ_DATETIME;  //8
    else if(strcmp(MessageName,"StartTransaction") == 0)
        return REQ_STARTTRANSACTION;  //9
    else if(strcmp(MessageName,"MeterValues") == 0)
        return REQ_METERVALUES;  //10
    else if(strcmp(MessageName,"OCPP") == 0)
        return REQ_OCPP;
    else if(strcmp(MessageName,"ConnectionTimeout") == 0)
        return REQ_CONNECTION_TIMEOUT;
     else 
        return REQ_UNKNOWN;  // Return unknown if no match is found
}

void process_uart_req_msg(const char *Data, const char *MessageName){
    msgProcessed.req = 0;
    ReqMessageType message = extractReqMessage(MessageName);
    if(message == 0){
        msgProcessed.req = 1;
        return;
    }
    
    switch (message) {
        case REQ_PROJECT:
            //Process Project message
            ESP_LOGI(MCU_COMM_TAG,"Processing Project: %s\n", Data);
            data.project = FORM_MSG;
            break;
        
        case REQ_NOC:
            //Process NOC Message 
            ESP_LOGI(MCU_COMM_TAG,"Processing NOC: %s\n", Data);
            data.noc = FORM_MSG;
            break;
        
        case REQ_BOOTNOTIFICATION:
            //Process Boot Notification Message
            ESP_LOGI(MCU_COMM_TAG,"Processing Boot Notification: %s\n", Data);
            data.bootNotification = FORM_MSG;
            break;

        case REQ_STATUSNOTIFICATION:
            //Process Status Notification Message
            ESP_LOGI(MCU_COMM_TAG,"Processing Status Notification: %s\n", Data);
            statusRequestReceived = true;
            
            if(Data != NULL && Data[0] == '1')
                data.statusNotification_1 = FORM_MSG;
            else if(Data != NULL && Data[0] == '2')
                data.statusNotification_2 = FORM_MSG;
            break;

        case REQ_CHANGEAVAILABILITY:
            //Process Change Availability Message
            ESP_LOGI(MCU_COMM_TAG,"Processing Change Availability: %s\n", Data);
            if(Data != NULL && Data[0] == '1')
                data.changeAvailability_1 = FORM_MSG;
            else if(Data != NULL && Data[0] == '2')
                data.changeAvailability_2 = FORM_MSG;
            break;

        case REQ_URL:
            //Process URL Message
            ESP_LOGI(MCU_COMM_TAG,"Processing URL: %s\n", Data);
            urlRequestReceived = true;
            data.url = FORM_MSG;
            break;
        
        case REQ_DEFAULTNETWORK:
            //Process Default Network Message
            ESP_LOGI(MCU_COMM_TAG,"Processing Default Network: %s\n", Data);
            data.defaultNetwork = FORM_MSG;
            break;

        case REQ_DATETIME:
            //Process Date Time Message
            ESP_LOGI(MCU_COMM_TAG,"Processing Date Time: %s\n", Data);
            data.dateTime = FORM_MSG;
            break;

        //Charging Session    
        case REQ_STARTTRANSACTION:
            //Process Start Transaction Message
            ESP_LOGI(MCU_COMM_TAG,"Processing Start Transaction Message: %s\n", Data);
            char stValue[3];
            extractData(Data,1,stValue);

            uint8_t stConnectorId = atoi(stValue);
            startTranConnector = stConnectorId;
            
            data.startTransaction = FORM_MSG;
            break;

        case REQ_METERVALUES:
        {
            //Process Meter Values Message
            ESP_LOGI(MCU_COMM_TAG,"Processing Meter Values Message: %s\n", Data);
            //data.statusNotification_1 = 0; //Reset Status Notification to allow sending Status Notification again if required during charging
            //ESP_LOGI("Main", "\x1b[36mdata.statusNotification_1 in Meter Values %d\x1b[0m", data.statusNotification_1);
            
            char conId[3];
            extractData(Data,1,conId);
            uint8_t localNum = atoi(conId);
            meterValueConnector = localNum;
            data.meterValue = FORM_MSG;
            break;
        }

        case REQ_OCPP:
            //Process OCPP Message
            ESP_LOGI(MCU_COMM_TAG,"Processing OCPP Message: %s\n", Data);
            data.ocpp_ver = FORM_MSG;
            break;

        case REQ_CONNECTION_TIMEOUT:
            //Process Connection Timeout Message
            ESP_LOGI(MCU_COMM_TAG,"Processing Connection Timeout Message: %s\n", Data);
            data.connectionTimeout = FORM_MSG;
            break;
        

        default:
            //Handle any other messages if necessary
            break;
    }
    msgProcessed.req = 1;
}
