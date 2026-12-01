/* LCD1602 4-bit GPIO driver for the Wokwi STM32F103 simulation.
 * The file name is retained so the STM32CubeIDE project keeps its source list.
 */

#include "i2c-lcd.h"

#define LCD_PORT_B GPIOB
#define LCD_PORT_A GPIOA
#define LCD_RS GPIO_PIN_12
#define LCD_E  GPIO_PIN_13
#define LCD_D4 GPIO_PIN_14
#define LCD_D5 GPIO_PIN_15
#define LCD_D6 GPIO_PIN_1
#define LCD_D7 GPIO_PIN_2

static void lcd_write_nibble(uint8_t nibble)
{
  HAL_GPIO_WritePin(LCD_PORT_B, LCD_D4, (nibble & 0x01U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_PORT_B, LCD_D5, (nibble & 0x02U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_PORT_A, LCD_D6, (nibble & 0x04U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_PORT_A, LCD_D7, (nibble & 0x08U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_PORT_B, LCD_E, GPIO_PIN_SET);
  HAL_Delay(1);
  HAL_GPIO_WritePin(LCD_PORT_B, LCD_E, GPIO_PIN_RESET);
  HAL_Delay(1);
}

static void lcd_write_byte(uint8_t value, GPIO_PinState rs)
{
  HAL_GPIO_WritePin(LCD_PORT_B, LCD_RS, rs);
  lcd_write_nibble(value >> 4);
  lcd_write_nibble(value & 0x0FU);
  HAL_Delay(1);
}

void lcd_send_cmd(char cmd)
{
  lcd_write_byte((uint8_t)cmd, GPIO_PIN_RESET);
}

void lcd_send_data(char data)
{
  lcd_write_byte((uint8_t)data, GPIO_PIN_SET);
}

void lcd_clear(void)
{
  lcd_send_cmd(0x01);
  HAL_Delay(2);
}

void lcd_put_cur(int row, int col)
{
  lcd_send_cmd((char)((row ? 0xC0U : 0x80U) + (uint8_t)col));
}

void lcd_init(void)
{
  GPIO_InitTypeDef gpio = {0};
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  gpio.Pin = LCD_RS | LCD_E | LCD_D4 | LCD_D5;
  HAL_GPIO_Init(LCD_PORT_B, &gpio);
  gpio.Pin = LCD_D6 | LCD_D7;
  HAL_GPIO_Init(LCD_PORT_A, &gpio);
  HAL_GPIO_WritePin(LCD_PORT_B, LCD_RS | LCD_E | LCD_D4 | LCD_D5, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_PORT_A, LCD_D6 | LCD_D7, GPIO_PIN_RESET);

  HAL_Delay(50);
  lcd_write_nibble(0x03);
  HAL_Delay(5);
  lcd_write_nibble(0x03);
  HAL_Delay(2);
  lcd_write_nibble(0x03);
  HAL_Delay(2);
  lcd_write_nibble(0x02);
  HAL_Delay(2);

  lcd_send_cmd(0x28); /* 4-bit, two lines */
  lcd_send_cmd(0x08); /* display off */
  lcd_clear();
  lcd_send_cmd(0x06); /* increment cursor */
  lcd_send_cmd(0x0C); /* display on */
}

void lcd_send_string(char *str)
{
  while (*str) lcd_send_data(*str++);
}
