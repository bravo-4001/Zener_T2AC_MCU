#ifndef OCPP_UART_H
#define OCPP_UART_H

#include "../../main/main.h"
#include "stdint.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define FORM_MSG                1
#define TX_MSG                  2

/* Confirmation message formats */
#define RESET_CNF                   "Reset:OK\r\n"
#define VERSION_CNF                 "Version:OK\r\n"
#define SMARTCHARGE_CNF             "SmartCharge:OK,%d\r\n"
#define INTERNET_CNF                "InternetStatus:OK\r\n"
#define WEBSOCKET_CNF               "WebsocketStatus:OK\r\n"
#define RSSI_CNF                    "RSSI:OK\r\n"
#define BOOT_NOTIFICATION_CNF       "BootNotification:OK\r\n"
#define LOCAL_LIST_CNF              "LocalListPresent:OK\r\n"
#define REMOTE_START_CNF            "RemoteStartTransaction:OK,%d\r\n"
#define REMOTE_STOP_CNF             "RemoteStopTransaction:OK,%d\r\n"
#define AUTHORIZE_CNF               "Authorize:OK,%d\r\n"


/* Data message formats */
#define RESET_DATA                  "Reset:Hard\r\n"
#define AUTHORIZE_DATA              "Authorize:%s,%d\r\n"
#define PROJECT_DATA                "Project:Type2AC%u\r\n"
#define DATETIME_DATA               "DateTime:%s\r\n"
#define OCPP_VERSION                "OCPP:%s\r\n"
#define NOC_DATA                    "NOC:%u\r\n"
#define CONNECTION_TIMEOUT_DATA     "ConnectionTimeout:%d\r\n"
#define DEFAULT_NETWORK             "DefaultNetwork:%s,%s\r\n"
#define URL_DATA                    "URL:%s,%s,%s,%d\r\n"
#define BOOTNOTIFICATION_DATA       "BootNotification:ZT-EVC-T2AC,Zenergize,%s\r\n"
#define STATUS_NOTIFICATION         "StatusNotification:%s,%s,%d\r\n"
#define CHANGEAVAILABILITY_DATA     "ChangeAvailability:%s,%d\r\n"
#define START_TRANSACTION_DATA      "StartTransaction:%.1f,%d\r\n"
#define METER_VALUE_DATA_SINGLE      "MeterValues:%.2f,%.2f,%u,%.2f,%.2f,%d\r\n"
#define METER_VALUE_DATA_THREE       "MeterValues:%.2f,%.2f,%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d\r\n"

//Hard Coded Data for Initial IMplementation
#define OCPP_PROTOCOL               "16"
//#define CONNECTION_TIMEOUT         (int)300
#define CONNECTION_TIMEOUT           (int)45

/* Transmission related variables*/
extern char msg[300];
extern char last_msg[300];
extern int message_length;
extern uint8_t message_connector ;
extern uint8_t remoteStartConnector;
extern uint8_t remoteStopConnector;
extern uint8_t startTranConnector ;
extern uint8_t meterValueConnector;
extern uint8_t authConnectorId;
extern bool urlRequestReceived;
extern bool statusRequestReceived;

typedef struct {
    char version[10];
    char onlineIdTag[15];
    float ocppChargerPowerLimit;
    float ocppGunAPowerLimit;
    float ocppGunACurrentLimit;
    bool  ocppInternetConnected;
    bool  ocppWebsocketConnected;
    bool bootNotificationReceived;
    bool localListpresent;
    uint8_t rssiStrength;
    uint8_t ocppConnectorId;
    bool remoteStartStatusFromOCPPServerConn1;
    bool remoteStopStatusFromOCPPServerConn1;
    bool authorizedOCPPServerConn1;
    bool startTransactionValueSentToOCPP;
} OCPPControllerData;
extern OCPPControllerData ocpp_data;

typedef struct {
    uint8_t data : 1; 
    uint8_t req : 1; 
    uint8_t conf : 1; 
    uint8_t uart : 1;
} MsgProcessed;
extern MsgProcessed msgProcessed;

typedef struct {
    uint8_t project : 2;
    uint8_t dateTime : 2;
    uint8_t ocpp_ver : 2;
    uint8_t noc : 2;
    uint8_t connectionTimeout : 2;
    uint8_t defaultNetwork : 2;
    uint8_t url : 2;
    uint8_t bootNotification : 2;
    uint8_t statusNotification_1 : 2;
    uint8_t statusNotification_2 : 2;
    uint8_t changeAvailability_1 : 2;
    uint8_t changeAvailability_2 : 2;
    uint8_t reset: 2;
    uint8_t startTransaction : 2;
    uint8_t meterValue : 2;
    uint8_t authorize : 2;
    uint8_t JAP : 2;
} DataMsgType;
extern DataMsgType data;

typedef struct {
} ReqMsgType;
extern ReqMsgType req;

typedef struct {
    uint8_t reset : 2;
    uint8_t version : 2;
    uint8_t smartCharge: 2;
    uint8_t internet : 2;
    uint8_t websocket : 2;
    uint8_t rssi : 2;
    uint8_t bootNotification : 2;
    uint8_t locallist : 2;
    uint8_t remoteStart : 2;
    uint8_t remoteStop : 2;
    uint8_t authorize : 2;
} ConfMsgType;
extern ConfMsgType cnf;

extern void extractData(const char *data, int numArgs, ...);
extern void ocpp_uart_transmission(void);
extern void process_uart_confirmation_msg(const char *Data, const char *MessageName);
extern void process_uart_data_msg(const char *Data, const char *MessageName);
extern void process_uart_req_msg(const char *Data, const char *MessageName);


#endif // OCPP_UART_H