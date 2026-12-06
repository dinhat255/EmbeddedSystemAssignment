/*
 * i2c-lcd.h - LCD interface shared with the F407 project. The F103 Wokwi
 * build implements it with a 4-bit GPIO HD44780 driver (i2c-lcd.c).
 */

#ifndef INC_I2C_LCD_H_
#define INC_I2C_LCD_H_

#include "main.h"

void lcd_init (void);   // initialize lcd

void lcd_send_cmd (char cmd);  // send command to the lcd

void lcd_send_data (char data);  // send data to the lcd

void lcd_send_string (char *str);  // send string to the lcd

void lcd_put_cur(int row, int col);  // put cursor at the entered position row (0 or 1), col (0-15);

void lcd_clear (void);


#endif /* INC_I2C_LCD_H_ */
