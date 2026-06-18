#include "ocppUart.h"
#include "../../main/main.h"

DataMsgType data={
    .project = 0,
    .dateTime = 0,
    .ocpp_ver = 0,
    .noc = 0 ,
    .reset = 0,
    .meterValue = 0
};

ReqMsgType req; 

ConfMsgType cnf={
    .reset = 0,
    .version = 0,
    .smartCharge = 0,
    .internet = 0,
    .websocket = 0,
    .rssi = 0,
    .bootNotification = 0,
    .remoteStart = 0,
    .remoteStop = 0,
    .authorize = 0
};

TickType_t last_msg_time = 0; // Timestamp of the last sent message
const TickType_t msg_delay = pdMS_TO_TICKS(1000); // 1-second delay for identical messages

void check_conf_message_to_send(){
    if(msg[0] != 0)
        return;

    // check if any conf message to send
    if(cnf.reset == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), RESET_CNF);
        cnf.reset = TX_MSG;
    }
    else if(cnf.version == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), VERSION_CNF);
        cnf.version = TX_MSG;
    }
    else if(cnf.smartCharge == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), SMARTCHARGE_CNF,message_connector);
        cnf.smartCharge = TX_MSG;
    }
    else if(cnf.internet == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),INTERNET_CNF);
        cnf.internet = TX_MSG;
    }
    else if(cnf.websocket == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),WEBSOCKET_CNF);
        cnf.websocket = TX_MSG;
    }
    else if(cnf.rssi == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),RSSI_CNF);
        cnf.rssi = TX_MSG;
    }
    else if(cnf.bootNotification == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),BOOT_NOTIFICATION_CNF);
        cnf.bootNotification = TX_MSG;
    }
    else if(cnf.locallist == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),LOCAL_LIST_CNF);
        cnf.locallist = TX_MSG;
    }
    else if(cnf.remoteStart == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),REMOTE_START_CNF,remoteStartConnector);
        cnf.remoteStart = TX_MSG;
    }
    else if(cnf.remoteStop == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),REMOTE_STOP_CNF,remoteStopConnector);
        cnf.remoteStop = TX_MSG;
    }
    else if(cnf.authorize == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),AUTHORIZE_CNF,authConnectorId);
        cnf.authorize = TX_MSG;
    }
    //TO DO.... Add more cases for this 
}
void check_data_message_to_send(){
    if(msg[0] != 0)
        return;
    // check if any data message to send
    if(data.project == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), PROJECT_DATA,
                          (firstTimeConfigData.noOfPhases == SINGLE_PHASE_AC) ? 1 : 3);
        data.project = TX_MSG;
    }
    else if(data.dateTime == FORM_MSG){
        char *dt = get_current_timestamp_utc();
        if (dt)
            ESP_LOGI(TIME_TAG, "UTC Timestamp: %s", dt);
        message_length = snprintf(msg, sizeof(msg), DATETIME_DATA,dt);
        data.dateTime = TX_MSG;
        free(dt);
    }
    else if(data.ocpp_ver == FORM_MSG){;
        message_length = snprintf(msg, sizeof(msg), OCPP_VERSION,OCPP_PROTOCOL);
        data.ocpp_ver = TX_MSG;
    }
    else if(data.noc == FORM_MSG){;
        message_length = snprintf(msg, sizeof(msg), NOC_DATA,firstTimeConfigData.num_connector);
        data.noc = TX_MSG;
    }
    else if(data.connectionTimeout == FORM_MSG){;
        message_length = snprintf(msg, sizeof(msg), CONNECTION_TIMEOUT_DATA,CONNECTION_TIMEOUT);
        data.connectionTimeout = TX_MSG;
    }
    else if(data.defaultNetwork == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), DEFAULT_NETWORK,SSID,Password);
        data.defaultNetwork = TX_MSG;
    }
    else if(data.url == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), URL_DATA,connectionConfiguration.url_str,
                                    connectionConfiguration.host_str,connectionConfiguration.port_str,connectionConfiguration.ocpp_security);
        data.url = TX_MSG;
    }
    else if(data.bootNotification == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg),BOOTNOTIFICATION_DATA,firstTimeConfigData.serialNumber);
        data.bootNotification = TX_MSG;
    }
    else if(data.statusNotification_1 == FORM_MSG){
        if(new_status == AVAILABLE){
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[0],errorCode[0],1);
        }
        else if(new_status == PREPARING)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[5],errorCode[0],1);
        else if(new_status == CHARGING)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[3],errorCode[0],1);
        else if(new_status == FINISHING)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[4],errorCode[faultReason],1);
        else if(new_status == FAULTED)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[2],errorCode[faultReason],1);
        else if(new_status == UNAVAILABLE)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[1],errorCode[0],1);
        data.statusNotification_1 = TX_MSG;
        ESP_LOGI("Main","\x1b[36mEntered into Status Notification TX Message\x1b[0m");
    }
    else if(data.statusNotification_2 == FORM_MSG){
        if(new_status == AVAILABLE)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[0],errorCode[0],2);
        else if(new_status == PREPARING)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[5],errorCode[0],2);
        else if(new_status == CHARGING)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[3],errorCode[0],2);
        else if(new_status == FAULTED)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[2],errorCode[faultReason],2);
        else if(new_status == UNAVAILABLE)
            message_length = snprintf(msg, sizeof(msg), STATUS_NOTIFICATION,connectorStatus[1],errorCode[0],2);
    }
    else if(data.changeAvailability_1 == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), CHANGEAVAILABILITY_DATA,
                                    (changeAvailabiltyFromServer1 == 1)? "Operative" :"Inoperative",1);
        data.changeAvailability_1 = TX_MSG;
    }
    else if(data.changeAvailability_2 == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), CHANGEAVAILABILITY_DATA,
                                (changeAvailabiltyFromServer2 == 1)? "Operative" :"Inoperative",2);
        data.changeAvailability_2 = TX_MSG;
    }
    else if(data.reset == FORM_MSG){
        message_length = snprintf(msg, sizeof(msg), RESET_DATA);
        data.reset = TX_MSG;
    }
    else if(data.startTransaction == FORM_MSG){
        load_session_energy_from_nvs(&energy_read);
        message_length = snprintf(msg, sizeof(msg),START_TRANSACTION_DATA,energy_read
                                    ,(startTranConnector == 1)? 1 : 2);
        ESP_LOGI(MCU_COMM_TAG,"Sending Start Transaction");
        data.startTransaction = TX_MSG;  
    }
    else if(data.meterValue == FORM_MSG)
    {
        load_session_energy_from_nvs(&energy_read);
        if (firstTimeConfigData.noOfPhases == SINGLE_PHASE_AC){
            message_length = snprintf(msg, sizeof(msg),METER_VALUE_DATA_SINGLE,
                energy_read, 
                Data_Sensed_LLC_Core0.instantaneous_power, 
                Data_Sensed_LLC_Core0.temperature, 
                Data_Sensed_LLC_Core0.phaseA_voltage, 
                Data_Sensed_LLC_Core0.phaseA_current, 
                meterValueConnector);
        }
        else if (firstTimeConfigData.noOfPhases == THREE_PHASE_AC)
        {
                message_length = snprintf(msg, sizeof(msg),METER_VALUE_DATA_THREE,
                energy_read,
                Data_Sensed_LLC.instantaneous_power,
                Data_Sensed_LLC.temperature,
                Data_Sensed_LLC.phaseA_voltage,
                Data_Sensed_LLC.phaseB_voltage,
                Data_Sensed_LLC.phaseC_voltage,
                Data_Sensed_LLC.phaseA_current,
                Data_Sensed_LLC.phaseB_current,
                Data_Sensed_LLC.phaseC_current,
                meterValueConnector);
       }
        data.meterValue = TX_MSG;
    }
    else if(data.authorize == FORM_MSG)
    {
        ESP_LOGI(MCU_COMM_TAG,"The Code has entered Authorize.data to send to OCPP Controller");
        message_length = snprintf(msg, sizeof(msg),AUTHORIZE_DATA,ocpp_data.onlineIdTag,ocpp_data.ocppConnectorId);
        data.authorize = TX_MSG;
    }
    
    //Here the Triggering of Message would also happen
}
void check_req_message_to_send(){
    if(msg[0] != 0)
        return;
}

void ocpp_uart_transmission(void){
    // check confimation message to send
    check_conf_message_to_send();
    check_data_message_to_send();
    check_req_message_to_send();

    // Check if the message should be sent
    if (msg[0]) {
        TickType_t current_time = xTaskGetTickCount();
        if (strcmp(last_msg, msg) != 0 || (current_time - last_msg_time) > msg_delay) {
            ESP_LOGI(MCU_COMM_TAG, "\n\033[38;2;255;105;180m Sending to LCU --> %s\033[0m", msg);
            uart_write_bytes(UART_NUM_2, msg, message_length);
            strncpy(last_msg, msg, sizeof(last_msg)); // Update the last sent message
            last_msg_time = current_time; // Update the timestamp
            
            /* Clear cnf flag*/

            cnf.reset = (cnf.reset == TX_MSG) ? 0 : cnf.reset;
            cnf.version = (cnf.version == TX_MSG) ? 0 : cnf.version;
            cnf.smartCharge = (cnf.smartCharge == TX_MSG) ? 0 : cnf.smartCharge;
            cnf.internet =  (cnf.internet == TX_MSG) ? 0 : cnf.internet;
            cnf.websocket = (cnf.websocket == TX_MSG) ? 0 : cnf.websocket;
            cnf.rssi = (cnf.rssi == TX_MSG) ? 0 : cnf.rssi;
            cnf.bootNotification = (cnf.bootNotification == TX_MSG) ? 0 : cnf.bootNotification;
            cnf.locallist = (cnf.locallist == TX_MSG) ? 0 : cnf.locallist;
            cnf.remoteStart = (cnf.remoteStart == TX_MSG) ? 0 : cnf.remoteStart;
            cnf.remoteStop = (cnf.remoteStop == TX_MSG) ? 0 : cnf.remoteStop;
            cnf.authorize = (cnf.authorize == TX_MSG) ? 0 : cnf.authorize;

            /* Clear data flag*/

            data.project = (data.project == TX_MSG) ? 0 : data.project;
            data.dateTime = (data.dateTime == TX_MSG) ? 0 : data.dateTime;
            data.ocpp_ver = (data.ocpp_ver == TX_MSG) ? 0 : data.ocpp_ver;
            data.noc      = (data.noc == TX_MSG)? 0 : data.noc;
            data.connectionTimeout = (data.connectionTimeout == TX_MSG)? 0 : data.connectionTimeout;
            data.defaultNetwork = (data.defaultNetwork == TX_MSG)? 0 : data.defaultNetwork;
            if(urlRequestReceived == true){
                data.url = (data.url == TX_MSG)? 0 : data.url;
                urlRequestReceived = false;
            }
            data.bootNotification = (data.bootNotification == TX_MSG)? 0 : data.bootNotification;
            if(statusRequestReceived == true){
                data.statusNotification_1 = (data.statusNotification_1 == TX_MSG)? 0 : data.statusNotification_1;
                statusRequestReceived = false;
            }
            data.statusNotification_2 = (data.statusNotification_2 == TX_MSG)? 0 : data.statusNotification_2;
            data.changeAvailability_1 = (data.changeAvailability_1 == TX_MSG)? 0 : data.changeAvailability_1;
            data.changeAvailability_2 = (data.changeAvailability_2 == TX_MSG)? 0 : data.changeAvailability_2;
           // data.startTransaction = (data.startTransaction == TX_MSG)? 0 : data.startTransaction;
            if(data.startTransaction == TX_MSG){
                data.startTransaction = 0;
                ocpp_data.startTransactionValueSentToOCPP = true;
            }
            data.meterValue = (data.meterValue == TX_MSG)? 0 : data.meterValue;
            
            /* Clear req flag*/
        }
        msg[0] = 0; // Clear the message buffer after sending
    }
}
