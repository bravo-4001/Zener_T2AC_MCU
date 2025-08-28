// #ifndef RFID_UART_H
// #define RFID_UART_H

#include "../../main/main.h"
#include "stdint.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern uint8_t rfid_swipe_count;
extern char rfid_tag1[15];
extern char rfid_tag2[15];

extern void init_uart(uart_port_t uart_num, int tx_pin, int rx_pin, int baud_rate);
extern void uart_rfid_rx_task(void *pvParameters);

// #endif // RFID_UART_H


