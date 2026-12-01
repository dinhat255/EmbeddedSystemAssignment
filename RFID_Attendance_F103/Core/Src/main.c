#include "main.h"
#include "defines.h"
#include "MFRC522.h"
#include "lcd_util.h"
#include "buzzer_util.h"
#include <stdio.h>
#include <string.h>

I2C_HandleTypeDef hi2c1;
SPI_HandleTypeDef hspi1;
UART_HandleTypeDef huart1;

static volatile uint8_t rx_byte;
static volatile uint8_t rx_length;
static volatile uint8_t line_ready;
static char rx_line[MAX_RX_BUFFER_SIZE];
static volatile uint8_t mode_button_pressed;

static RFID_Mode rfid_mode = RFID_READ;
static SERIAL_Status serial_status = SERIAL_PENDING;
static uint32_t last_heartbeat;
static uint32_t last_lcd_message;
static uint32_t last_scan;
static uint32_t last_card_seen;
static uint8_t response_on_lcd;
static char last_uid[12];
static char current_uid[12];

static void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART1_UART_Init(void);
#if WOKWI_SOFT_UART
static void soft_uart_init(void);
static void soft_uart_receive(void);
#endif
static void update_leds(void);
static void process_serial_line(char *line);
static void accept_serial_byte(uint8_t value);

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
  if (pin == GPIO_PIN_0) mode_button_pressed = 1;
#if WOKWI_SOFT_UART
  else if (pin == GPIO_PIN_10) soft_uart_receive();
#endif
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance != USART1) return;
  accept_serial_byte(rx_byte);
#if !WOKWI_SOFT_UART
  HAL_UART_Receive_IT(&huart1, (uint8_t *)&rx_byte, 1);
#endif
}

static void accept_serial_byte(uint8_t value)
{
#if WOKWI_SOFT_UART
  HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_3);
#endif
  if (value == '\n') {
    if (!line_ready) {
      rx_line[rx_length] = '\0';
      line_ready = 1;
    }
    rx_length = 0;
  } else if (!line_ready && value != '\r') {
    if (rx_length < MAX_RX_BUFFER_SIZE - 1) {
      rx_line[rx_length++] = (char)value;
    } else {
      rx_length = 0;
    }
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1) {
#if !WOKWI_SOFT_UART
    HAL_UART_Receive_IT(&huart1, (uint8_t *)&rx_byte, 1);
#endif
  }
}

static void update_leds(void)
{
  const uint16_t pins = RFID_READ_LED_PIN | RFID_SAVE_LED_PIN |
                        SERIAL_PENDING_LED_PIN | SERIAL_ERR_LED_PIN;
  HAL_GPIO_WritePin(STM_LED_PORT, pins, GPIO_PIN_RESET);
  if (serial_status == SERIAL_PENDING)
    HAL_GPIO_WritePin(STM_LED_PORT, SERIAL_PENDING_LED_PIN, GPIO_PIN_SET);
  else if (serial_status == SERIAL_ERR)
    HAL_GPIO_WritePin(STM_LED_PORT, SERIAL_ERR_LED_PIN, GPIO_PIN_SET);
  else
    HAL_GPIO_WritePin(STM_LED_PORT,
                      rfid_mode == RFID_READ ? RFID_READ_LED_PIN : RFID_SAVE_LED_PIN,
                      GPIO_PIN_SET);
}

static void process_serial_line(char *line)
{
  if (strcmp(line, "H|STM32PY") == 0) {
    last_heartbeat = HAL_GetTick();
    if (serial_status != SERIAL_OK) {
      serial_status = SERIAL_OK;
      update_leds();
      printRfidModeMessage(rfid_mode);
      SerialOkBeep();
    }
    return;
  }
  if (serial_status != SERIAL_OK || line[1] != '|') return;

  if (line[0] == 'R') {
    if (strcmp(&line[2], "ERR") == 0) {
      printUserNotFound();
      UserNotFoundBeep();
    } else {
      printSerialReadResponse(&line[2]);
      Beep();
    }
  } else if (line[0] == 'S') {
    if (strcmp(&line[2], "OK") == 0) {
      printSerialSavedUID(current_uid);
      UserSavedBeep();
    } else if (strcmp(&line[2], "DUP") == 0) {
      printDuplicateSave();
      UserNotFoundBeep();
    } else {
      printSavingWentWrong();
    }
  } else {
    return;
  }
  response_on_lcd = 1;
  last_lcd_message = HAL_GetTick();
}

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_I2C1_Init();
  MX_SPI1_Init();
  MX_USART1_UART_Init();
#if WOKWI_SOFT_UART
  soft_uart_init();
#endif
  MFRC522_Init();
  lcd_init();
  printSerialWaitingMessage();
  update_leds();
  HAL_UART_Transmit(&huart1, (uint8_t *)"BOOT\n", 5, 100);
#if !WOKWI_SOFT_UART
  HAL_UART_Receive_IT(&huart1, (uint8_t *)&rx_byte, 1);
#endif

  for (;;) {
    if (line_ready) {
      char line[MAX_RX_BUFFER_SIZE];
      __disable_irq();
      memcpy(line, rx_line, sizeof(line));
      line_ready = 0;
      __enable_irq();
      process_serial_line(line);
    }

    if (mode_button_pressed) {
      mode_button_pressed = 0;
      if (serial_status == SERIAL_OK) {
        rfid_mode = rfid_mode == RFID_READ ? RFID_SAVE : RFID_READ;
        last_uid[0] = '\0';
        update_leds();
        printRfidModeMessage(rfid_mode);
        response_on_lcd = 0;
        Beep();
      }
    }

    const uint32_t now = HAL_GetTick();
    if (serial_status == SERIAL_OK && now - last_heartbeat > HEARTBEAT_TIMEOUT_MS) {
      serial_status = SERIAL_ERR;
      update_leds();
      printSerialErrorMessage();
      SerialErrBeep();
    }
    if (serial_status != SERIAL_OK) {
      HAL_Delay(10);
      continue;
    }

    if (response_on_lcd && now - last_lcd_message > LCD_MESSAGE_TIME_MS) {
      printRfidModeMessage(rfid_mode);
      response_on_lcd = 0;
    }
    if (now - last_scan < 100) continue;
    last_scan = now;

    uint8_t uid[5] = {0};
    if (MFRC522_Check(uid) == MI_OK) {
      char uid_text[12];
      snprintf(uid_text, sizeof(uid_text), "%02X %02X %02X %02X",
               uid[0], uid[1], uid[2], uid[3]);
      last_card_seen = now;
      if (strcmp(uid_text, last_uid) != 0) {
        char request[16];
        strcpy(last_uid, uid_text);
        strcpy(current_uid, uid_text);
        int count = snprintf(request, sizeof(request), "%c %s\n",
                             rfid_mode == RFID_READ ? '0' : '1', uid_text);
        HAL_UART_Transmit(&huart1, (uint8_t *)request, (uint16_t)count, 100);
      }
    } else if (now - last_card_seen > 500) {
      last_uid[0] = '\0';
    }
  }
}

static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};
  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState = RCC_HSE_ON;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();
  clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                  RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV2;
  clk.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK) Error_Handler();
}

static void MX_I2C1_Init(void)
{
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK) Error_Handler();
}

static void MX_SPI1_Init(void)
{
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK) Error_Handler();
}

static void MX_USART1_UART_Init(void)
{
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 9600;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  if (HAL_UART_Init(&huart1) != HAL_OK) Error_Handler();
}

#if WOKWI_SOFT_UART
static uint32_t soft_uart_bit_cycles;

static void soft_uart_wait_until(uint32_t target)
{
  while ((int32_t)(DWT->CYCCNT - target) < 0) {}
}

static void soft_uart_init(void)
{
  GPIO_InitTypeDef gpio = {0};
  /* TIM2 is only 16 bits on the F103; its counter wraps during UART traffic.
     The Cortex-M3 cycle counter provides a 32-bit timing source instead. */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  soft_uart_bit_cycles = HAL_RCC_GetHCLKFreq() / 9600U;

  gpio.Pin = GPIO_PIN_3;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &gpio);

  gpio.Pin = GPIO_PIN_10;
  gpio.Mode = GPIO_MODE_IT_FALLING;
  gpio.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &gpio);
  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
}

static void soft_uart_receive(void)
{
  EXTI->IMR &= ~EXTI_IMR_MR10;
  const uint32_t start = DWT->CYCCNT;
  uint32_t sample_time = start + soft_uart_bit_cycles + soft_uart_bit_cycles / 2U;
  uint8_t value = 0;
  for (uint8_t bit = 0; bit < 8; ++bit) {
    soft_uart_wait_until(sample_time);
    if (GPIOA->IDR & GPIO_PIN_10) value |= (uint8_t)(1U << bit);
    sample_time += soft_uart_bit_cycles;
  }
  EXTI->PR = EXTI_PR_PR10;
  EXTI->IMR |= EXTI_IMR_MR10;
  accept_serial_byte(value);
}

#endif

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef gpio = {0};
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4 | GPIO_PIN_8, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(GPIOB, RFID_READ_LED_PIN | RFID_SAVE_LED_PIN |
                    SERIAL_PENDING_LED_PIN | SERIAL_ERR_LED_PIN, GPIO_PIN_RESET);
  gpio.Pin = GPIO_PIN_4 | GPIO_PIN_8;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &gpio);
  gpio.Pin = RFID_READ_LED_PIN | RFID_SAVE_LED_PIN |
             SERIAL_PENDING_LED_PIN | SERIAL_ERR_LED_PIN;
  HAL_GPIO_Init(GPIOB, &gpio);
  gpio.Pin = GPIO_PIN_0;
  gpio.Mode = GPIO_MODE_IT_RISING;
  gpio.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(GPIOA, &gpio);
  HAL_NVIC_SetPriority(EXTI0_IRQn, 2, 0);
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

void Error_Handler(void)
{
  __disable_irq();
  while (1) {}
}
