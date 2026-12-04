#ifndef RFID_ATTENDANCE_MAIN_H
#define RFID_ATTENDANCE_MAIN_H

#include "stm32f1xx_hal.h"

extern I2C_HandleTypeDef hi2c1;
extern SPI_HandleTypeDef hspi1;
extern UART_HandleTypeDef huart1;

/* Map the shared F407 application UART name onto F103 USART1. */
#define huart2 huart1
void app_uart_start_rx(void);
void Error_Handler(void);

#endif
