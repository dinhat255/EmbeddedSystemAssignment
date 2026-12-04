#ifndef RFID_ATTENDANCE_DEFINES_H
#define RFID_ATTENDANCE_DEFINES_H

#include "main.h"

/* Wokwi receives USART1 RX through GPIO timing; USART1 TX uses hardware.
   Set to 0 when building this project for a physical STM32F103 board. */
#define WOKWI_SOFT_UART 1
/* Wokwi's F103 SPI master clocks the reader but returns zero in SPI1->DR. */
#define WOKWI_SOFT_SPI 1

#define MFRC522_SPI       (&hspi1)
#define MFRC522_CS_PORT   GPIOA
#define MFRC522_CS_PIN    GPIO_PIN_4
#define MFRC522_RST_PORT  GPIOB
#define MFRC522_RST_PIN   GPIO_PIN_8

#define BUZZER_PORT       GPIOA
#define BUZZER_PIN        GPIO_PIN_8

#define STM_LED_PORT          GPIOB
#define RFID_READ_LED_PIN     GPIO_PIN_0
#define RFID_SAVE_LED_PIN     GPIO_PIN_1
#define SERIAL_PENDING_LED_PIN GPIO_PIN_10
#define SERIAL_ERR_LED_PIN    GPIO_PIN_11

#define MAX_RX_BUFFER_SIZE    32
#define HEARTBEAT_TIMEOUT_MS 6000U
#define LCD_MESSAGE_TIME_MS  3000U

typedef enum { RFID_READ = 0, RFID_SAVE = 1 } RFID_Mode;
typedef enum { SERIAL_PENDING = 0, SERIAL_OK = 1, SERIAL_ERR = 2 } SERIAL_Status;

#endif
