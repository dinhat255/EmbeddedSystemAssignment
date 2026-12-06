/* F407 application running through the F103/Wokwi hardware adapter. */
#include "main.h"
#include "defines.h"
#include "app.h"
#include "trace.h"
#include "MFRC522.h"
#include "lcd_util.h"
#include "buzzer_util.h"
#include <stdio.h>

I2C_HandleTypeDef hi2c1;
SPI_HandleTypeDef hspi1;
UART_HandleTypeDef huart1;
static uint8_t rx_byte;
volatile uint32_t g_rc522_version;
MFRC522_Diagnostics g_rc522_diag;

static void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART1_UART_Init(void);
#if WOKWI_SOFT_UART
static void soft_uart_init(void);
static void soft_uart_receive(void);
#endif
static void accept_serial_byte(uint8_t value) { app_uart_rx_isr(value); }
void HAL_GPIO_EXTI_Callback(uint16_t pin) {
  if (pin == GPIO_PIN_0) app_button_isr();
#if WOKWI_SOFT_UART
  else if (pin == GPIO_PIN_10) soft_uart_receive();
#endif
}
void app_uart_start_rx(void) {
#if !WOKWI_SOFT_UART
  HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
#endif
}
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart->Instance == USART1) {
    accept_serial_byte(rx_byte);
    app_uart_start_rx();
  }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
  if (uart->Instance == USART1) app_uart_start_rx();
}
/* Diagnostic printf goes to ITM, never into the attendance UART protocol. */
int __io_putchar(int ch) { return (int)ITM_SendChar((uint32_t)ch); }

static void buzzer_pwm_init(void) {
  GPIO_InitTypeDef gpio = {0};
  uint32_t timer_clock = HAL_RCC_GetPCLK2Freq();
  if ((RCC->CFGR & RCC_CFGR_PPRE2) != RCC_CFGR_PPRE2_DIV1) {
    timer_clock *= 2U;
  }
  __HAL_RCC_TIM1_CLK_ENABLE();
  TIM1->CR1 = 0;
  /* 300 kHz counter: all chosen tones use ARR/CCR below 256.
     PSC=239 at 72 MHz also fits the current Wokwi timer model. */
  TIM1->PSC = timer_clock / 300000U - 1U;
  TIM1->ARR = 149U;
  TIM1->CCR1 = 0;
  TIM1->CCMR1 = TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1PE;
  TIM1->CCER = TIM_CCER_CC1E;
  TIM1->BDTR = TIM_BDTR_MOE;
  TIM1->EGR = TIM_EGR_UG;
  TIM1->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
  gpio.Pin = BUZZER_PIN;
  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(BUZZER_PORT, &gpio);
}

void board_buzzer_write(uint8_t on) {
  TIM1->CCR1 = on ? (TIM1->ARR + 1U) / 2U : 0U;
}

void board_buzzer_frequency(uint16_t hz) {
  /* Called with the output muted, before starting a new pattern. */
  TIM1->CCR1 = 0;
  TIM1->ARR = 300000U / hz - 1U;
  TIM1->EGR = TIM_EGR_UG;
}

int main(void) {
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  buzzer_pwm_init();
  MX_I2C1_Init();
  MX_SPI1_Init();
  MX_USART1_UART_Init();
#if WOKWI_SOFT_UART
  soft_uart_init();
#endif
  trace_init();
  MFRC522_Init();
  g_rc522_version = MFRC522_ReadVersion();
  MFRC522_Diagnose(&g_rc522_diag);
  lcd_init();
  printWelcomeMessage();
  HAL_Delay(2000);
  sched_run();
  for (;;) {}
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
