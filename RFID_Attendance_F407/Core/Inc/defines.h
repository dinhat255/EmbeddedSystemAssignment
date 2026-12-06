// Shared definitions for the STM32F407 RFID attendance firmware.

#ifndef DEFINES_H
#define DEFINES_H

// RC522 MODULE DEFINES

/* SPI peripheral connected to the RC522 */
#define MFRC522_SPI 						(&hspi1)

/* RC522 chip select (module pin SDA) */
#define MFRC522_CS_PORT                 	GPIOD
#define MFRC522_CS_PIN                  	GPIO_PIN_7

// BUZZER MODULE DEFINES

#define BUZZER_PORT 						BUZZER_OUTPUT_GPIO_Port /* PD6, header P2 pin 30 */
#define BUZZER_PIN 							BUZZER_OUTPUT_Pin

// STM32 BUILT-IN LED DEFINES

#define STM_LED_PORT						GPIOD

#define RFID_READ_LED_PIN					GPIO_PIN_12 // GREEN LED
#define RFID_SAVE_LED_PIN					GPIO_PIN_15 // BLUE LED

#define SERIAL_PENDING_LED_PIN				GPIO_PIN_13 // ORANGE LED
#define SERIAL_ERR_LED_PIN					GPIO_PIN_14 // RED LED

#define MAX_RX_BUFFER_SIZE					32
#define HEARTBEAT_TIMEOUT_MS				6000

#define LCD_MESSAGE_TIME_MS 				3000

// RFID Types

typedef enum {
	RFID_READ = 0, RFID_SAVE = 1
} RFID_Mode;

// SERIAL COMM Types

typedef enum {
	SERIAL_PENDING = 0, SERIAL_OK = 1, SERIAL_ERR = 2
} SERIAL_Status;

// LCD DEFINES

// MAIN LOGIC DEFINES

#endif // DEFINES_H
