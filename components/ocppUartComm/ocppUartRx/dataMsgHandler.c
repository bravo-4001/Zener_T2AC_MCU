#include "../ocppUart.h"
#include "../../main/main.h"
#include "../../NVS/SaveNVSdata.h"

float string_to_float(const char *power_str) {
    float value = 0.0f;
    sscanf(power_str, "%f", &value);       
    return roundf(value * 10.0f) / 10.0f; // keep 1 decimal
}

//Enum for Data Messages 
typedef enum {
    DATA_UNKNOWN = 0,
    DATA_RESET = 1,
    DATA_VERSION,
    DATA_INTERNETSTATUS,
    DATA_WEBSOCKETSTATUS,
    DATA_SMARTCHARGE,
    DATA_LOCALLISTPRESENT,
    DATA_BOOTNOTIFICATION,
    //Authorization Methods
    DATA_REMOTESTARTTRANSACTION,
    DATA_AUTHORIZE,
    DATA_LOCALLISTCONFIG,
    //Terminating Charging Session
    DATA_REMOTESTOPTRANSACTION,
    DATA_NAP,
    DATA_SSID,
    DATA_JAP,
    DATA_RESERVENOW,
    DATA_CANCELRESERVATION,
    DATA_CHANGEAVAILABILITY,
    DATA_RSSI
}DataMessageType;

DataMessageType extractDataMessage(const char *MessageName) {
    if (strcmp(MessageName, "Reset") == 0)
        return DATA_RESET;
    else if(strcmp(MessageName, "InternetStatus") == 0)
        return DATA_INTERNETSTATUS;
    else if(strcmp(MessageName,"WebsocketStatus") == 0)
        return DATA_WEBSOCKETSTATUS;
    else if(strcmp(MessageName,"SmartCharge") == 0)
        return DATA_SMARTCHARGE;
    else if(strcmp(MessageName,"LocalListPresent") == 0)
        return DATA_LOCALLISTPRESENT;
    else if(strcmp(MessageName,"BootNotification") == 0)
        return DATA_BOOTNOTIFICATION;
    else if(strcmp(MessageName,"RemoteStartTransaction")== 0)
        return DATA_REMOTESTARTTRANSACTION;
    else if(strcmp(MessageName,"Authorize")== 0)
        return DATA_AUTHORIZE;
    else if(strcmp(MessageName,"LocalListConflict")== 0)
        return DATA_LOCALLISTCONFIG;
    else if(strcmp(MessageName,"NAP")== 0)
        return DATA_NAP;
    else if(strcmp(MessageName,"SSID")== 0)
        return DATA_SSID;
    else if(strcmp(MessageName,"JAP")== 0)
        return DATA_JAP;
    else if(strcmp(MessageName,"ReserveNow")== 0)
        return DATA_RESERVENOW;
    else if(strcmp(MessageName,"CancelReservation")== 0)
        return DATA_CANCELRESERVATION;
    else if(strcmp(MessageName,"ChangeAvailability")== 0)
        return DATA_CHANGEAVAILABILITY;
    else if(strcmp(MessageName,"Version")== 0)
        return DATA_VERSION;
    else if(strcmp(MessageName,"RSSI")== 0)
        return DATA_RSSI;
    else if(strcmp(MessageName,"RemoteStopTransaction")== 0)
        return DATA_REMOTESTOPTRANSACTION;
    else{
        ESP_LOGI("Data","Message @ Data is %s",MessageName);
        return DATA_UNKNOWN; 
    }
}

void process_uart_data_msg(const char *Data, const char *MessageName){
    msgProcessed.data = 0;
    DataMessageType message = extractDataMessage(MessageName);
    printf("message %d \n",message);
    if(message == 0){
        msgProcessed.data = 1;
        return;
    }
    switch (message) 
    {
        case DATA_RESET:
            // Process Reset message
            ESP_LOGI(MCU_COMM_TAG, "Processing Reset message: %s", Data);
            resetSentForSyncToOcpp = true;
            data.reset = 0;
            cnf.reset = FORM_MSG;
            break;
        
        case DATA_VERSION:
            // Process Version message
            ESP_LOGI(MCU_COMM_TAG, "Processing Version message: %s", Data);
            extractData(Data, 1, ocpp_data.version);
            ESP_LOGI(OCPP_DATA_TAG, "OCPP Version set to: %s", ocpp_data.version);
            cnf.version = FORM_MSG;
            break;
        
        case DATA_INTERNETSTATUS:
            // Process Internet message
            ESP_LOGI(MCU_COMM_TAG, "Processing Internet message: %s", Data);
            char internetStatusString[3];
            extractData(Data,1,internetStatusString);
            
            if(internetStatusString[0] == '1')
                ocpp_data.ocppInternetConnected = true;
            else 
                ocpp_data.ocppInternetConnected = false;

            cnf.internet = FORM_MSG;
            break;

        case DATA_WEBSOCKETSTATUS:
            // Process Websocket message
            ESP_LOGI(MCU_COMM_TAG, "Processing Websocket message: %s", Data);
            char wsStatusString[3];
            extractData(Data,1,wsStatusString);
            
            if(wsStatusString[0] == '1')
                ocpp_data.ocppWebsocketConnected = true;
            else 
                ocpp_data.ocppWebsocketConnected = false;

            cnf.websocket = FORM_MSG;
            break;

        case DATA_SMARTCHARGE:
        {
            ESP_LOGI(MCU_COMM_TAG, "Processing SmartCharge message: %s", Data);
            //----- Parse the data and store into NVS --------- 
            char limitType[3];
            char limitValue[10];
            char connId[5];
            extractData(Data, 3, limitType, limitValue, connId);
            uint8_t connectorId = atoi(connId);
            ESP_LOGI(MCU_COMM_TAG, "Decoded -> Type: %s, Value: %s, Connector: %s",
                        limitType,
                        limitValue,
                        connId);

            if(strcmp(limitType,"W") == 0)
            {
                if(connectorId== 0){
                    ocpp_data.ocppChargerPowerLimit = string_to_float(limitValue);
                }
                else if(connectorId == 1){
                    ocpp_data.ocppGunAPowerLimit = string_to_float(limitValue);
                }
            }
            else if(strcmp(limitType,"A") == 0)
            {
                if(connectorId == 1){
                    ocpp_data.ocppGunACurrentLimit = string_to_float(limitValue);
                }
            }
            cnf.smartCharge = FORM_MSG;
            message_connector = connectorId;
            break;
        }
            
        case DATA_LOCALLISTPRESENT:
            // Process LocalList message
            ESP_LOGI(MCU_COMM_TAG, "Processing LocalList message: %s", Data);
            char numValue[3];
            extractData(Data,1,numValue);
            uint8_t localListNumericValue = atoi(numValue);

            if(localListNumericValue == 1)
                ocpp_data.localListpresent = true;
            else if(localListNumericValue == 0)
                ocpp_data.localListpresent = false;
            
            cnf.locallist = FORM_MSG;
            break;
        
        case DATA_BOOTNOTIFICATION:
            // Process BootNotification message
            ESP_LOGI(MCU_COMM_TAG, "Processing BootNotification message: %s", Data);
            char value[15];
            extractData(Data,1,value);
            
            if(strcmp(value,"Accepted") == 0){
                ocpp_data.bootNotificationReceived = true;
            }
            cnf.bootNotification = FORM_MSG;
            break;

        case DATA_REMOTESTARTTRANSACTION:
            //Process Remote Transaction
            ESP_LOGI(MCU_COMM_TAG, "Processing Remote Transaction message: %s", Data);
            char remoteStartConnValue[3];
            extractData(Data,1,remoteStartConnValue);
            uint8_t reConnectorId = atoi(remoteStartConnValue);
            remoteStartConnector = reConnectorId;
            if(remoteStartConnector == 1)
                ocpp_data.remoteStartStatusFromOCPPServerConn1 = true;
            cnf.remoteStart = FORM_MSG;
            break;

        case DATA_AUTHORIZE:{
            //Process Authorize 
            ESP_LOGI(MCU_COMM_TAG, "Processing Authorize message from OCPP: %s", Data);
            char status[15];
            char conId[3];

            extractData(Data,2,status,conId);
            authConnectorId = atoi(conId);

            if(authConnectorId == ocpp_data.ocppConnectorId && strcmp(status,"Accepted") == 0){
                ESP_LOGI(MCU_COMM_TAG, "Status from OCPP Accepted");
                ocpp_data.authorizedOCPPServerConn1 = true;
                if(bleInitiated){
                    send_charging_session_notification_other(conn_handle, notify_charging_session_handle, CHARGING_PIN, 1);  //Success Indicated to BLE 
                    bleInitiated = false;
                }
            }
            else if(authConnectorId == ocpp_data.ocppConnectorId && strcmp(status,"Rejected") == 0){
                ESP_LOGI(MCU_COMM_TAG, "Status from OCPP Rejected");
                memset(ocpp_data.onlineIdTag,0,sizeof(ocpp_data.onlineIdTag));
                rfid_swipe_count_core0 = 0;
                resetRFIDSwipeCountCore0 = true;
                ESP_LOGI(MCU_COMM_TAG,"The value of OCPP tag %s and swipe count %d",ocpp_data.onlineIdTag,rfid_swipe_count_core0);
                if(bleInitiated){
                    send_charging_session_notification_other(conn_handle, notify_charging_session_handle, CHARGING_PIN, 0);  //Failure Indicated to BLE 
                    bleInitiated = false;
                }
            }

            cnf.authorize = FORM_MSG;
            break;
        }

        case DATA_LOCALLISTCONFIG:
            //Process Local List  
            ESP_LOGI(MCU_COMM_TAG, "Processing Local List message: %s", Data);
            break;

        case DATA_REMOTESTOPTRANSACTION:{
            //Process Remote Transaction 
            ESP_LOGI(MCU_COMM_TAG, "Processing Remote Transaction message: %s", Data);
            char remoteStopConnValue[3];
            extractData(Data,1,remoteStopConnValue);
            uint8_t reConnectorId = atoi(remoteStopConnValue);
            remoteStopConnector = reConnectorId;
            if(remoteStopConnector == 1){
                ocpp_data.remoteStopStatusFromOCPPServerConn1 = true;
            }
            cnf.remoteStop = FORM_MSG;
            break;
        }

        case DATA_NAP:
            //Process NAP 
            ESP_LOGI(MCU_COMM_TAG, "Processing NAP message: %s", Data);
            break;
        
        case DATA_SSID:
            //Process NAP 
            ESP_LOGI(MCU_COMM_TAG, "Processing SSID message: %s", Data);
            break;
        
        case DATA_JAP:
            //Process JAP 
            ESP_LOGI(MCU_COMM_TAG, "Processing JAP message: %s", Data);
            break;

        case DATA_RESERVENOW:
            //Process Reserve Now  
            ESP_LOGI(MCU_COMM_TAG, "Processing Reserve Now message: %s", Data);
            break;

        case DATA_CANCELRESERVATION:
            //Process Cancel Reserve 
            ESP_LOGI(MCU_COMM_TAG, "Processing Cancel Reserve message: %s", Data);
            break;

        case DATA_CHANGEAVAILABILITY:
            //Process Change Availability 
            ESP_LOGI(MCU_COMM_TAG, "Processing Change Availability  message: %s", Data);
            //Updated Code on 14/10/2025
            //1) Change Availability - "Status" & "ConnectorId"
            // char change_status[15];
            // char connector_Id[3];
            // extractData(Data,2,change_status,connector_Id);

            // if(strcmp(connector_Id,"1") && strcmp(change_status,"Operative"))
            //     changeAvailabiltyFromServer1 = OPERATIVE;
            // else if(strcmp(connector_Id,"1") && strcmp(change_status,"Inoperative"))
            //     changeAvailabiltyFromServer1 = INOPERATIVE;
            // else if(strcmp(connector_Id,"2") && strcmp(change_status,"Operative"))
            //     changeAvailabiltyFromServer2 = OPERATIVE;
            // else if(strcmp(connector_Id,"2") && strcmp(change_status,"Inoperative"))
            //     changeAvailabiltyFromServer2 = INOPERATIVE;
            break;

        case DATA_RSSI:
            //Process Change Availability 
            ESP_LOGI(MCU_COMM_TAG, "Processing RSSI message: %s", Data);
            //data.statusNotification_1 = 0;
            //ESP_LOGI("Main", "\x1b[36mdata.statusNotification_1 in RSSI Data %d\x1b[0m", data.statusNotification_1);
            
            char rssiString[3];
            extractData(Data,1,rssiString);
            
            if(rssiString[0] == '1')
                ocpp_data.rssiStrength = 1;
            else if(rssiString[0] == '2') 
                ocpp_data.rssiStrength = 2;
            else if(rssiString[0] == '3') 
                ocpp_data.rssiStrength = 3;
            else if(rssiString[0] == '4') 
                ocpp_data.rssiStrength = 4;

            cnf.rssi = FORM_MSG;
            break;
        
        
        default:
            //Handle any unrecognized cases (this should never be hit with proper enum definition)
            ESP_LOGI(MCU_COMM_TAG, "Unrecognized data message: %s", Data);
            break;
    }
    msgProcessed.data = 1;
}
