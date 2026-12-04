/* Mock HAL for host tests of app.c */
#ifndef MOCK_MAIN_H
#define MOCK_MAIN_H
#include <stdint.h>
typedef struct { uint32_t ODR; } GPIO_TypeDef;
extern GPIO_TypeDef mock_gpioa, mock_gpiob, mock_gpiod;
#define GPIOA (&mock_gpioa)
#define GPIOB (&mock_gpiob)
#define GPIOD (&mock_gpiod)
#define GPIO_PIN_0  0x0001U
#define GPIO_PIN_1  0x0002U
#define GPIO_PIN_4  0x0010U
#define GPIO_PIN_8  0x0100U
#define GPIO_PIN_10 0x0400U
#define GPIO_PIN_11 0x0800U
#define GPIO_PIN_6  0x0040U
#define GPIO_PIN_7  0x0080U
#define GPIO_PIN_12 0x1000U
#define GPIO_PIN_13 0x2000U
#define GPIO_PIN_14 0x4000U
#define GPIO_PIN_15 0x8000U
#define BUZZER_OUTPUT_Pin GPIO_PIN_6
#define BUZZER_OUTPUT_GPIO_Port GPIOD
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;
typedef enum { HAL_OK = 0, HAL_ERROR } HAL_StatusTypeDef;
typedef struct { int id; } UART_HandleTypeDef;
typedef struct { int id; } SPI_HandleTypeDef;
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState s);
void HAL_GPIO_TogglePin(GPIO_TypeDef *port, uint16_t pin);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t t);
void HAL_Delay(uint32_t ms);
#endif
