/*
 * i2c-lcd.h - HD44780 + PCF8574 I2C LCD driver (see i2c-lcd.c for credits).
 */

#ifndef INC_I2C_LCD_H_
#define INC_I2C_LCD_H_

#include "main.h"

void lcd_init (void);   // initialize lcd

void lcd_send_cmd (char cmd);  // send command to the lcd

void lcd_send_data (char data);  // send data to the lcd

void lcd_send_string (char *str);  // send string to the lcd

void lcd_put_cur(int row, int col);  // put cursor at row (0-1, or 0-3 on a 20x4), col (0-19)

void lcd_clear (void);


#endif /* INC_I2C_LCD_H_ */
