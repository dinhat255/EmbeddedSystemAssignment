#include <stdio.h>
#include <string.h>
#include "main.h"
#include "i2c-lcd.h"
#include "MFRC522.h"
#include "trace.h"
#include "app.h"
#include "defines.h"

GPIO_TypeDef mock_gpioa, mock_gpiob, mock_gpiod;
uint16_t mock_buzzer_hz;
void board_buzzer_frequency(uint16_t hz) { mock_buzzer_hz = hz; }
UART_HandleTypeDef huart2;
char uart_out[256];
int uart_count;
/* LCD size of the board under test (run_sil.py passes it): F407 20x4, F103 16x2. */
#ifndef SIL_LCD_ROWS
#define SIL_LCD_ROWS 2
#define SIL_LCD_COLS 16
#endif
char screen[SIL_LCD_ROWS][SIL_LCD_COLS + 1];
static int cur_r, cur_c;
uint32_t fake_us;
app_event_t posted;
int posted_count;
uint8_t card_uid[4];
int card_present;

void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s) { if (s) p->ODR |= pin; else p->ODR &= ~(uint32_t)pin; }
void HAL_GPIO_TogglePin(GPIO_TypeDef *p, uint16_t pin) { p->ODR ^= pin; }
/* Model the F103 carrier gate; host tests verify the beep envelope only. */
void board_buzzer_write(uint8_t on) {
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t t)
{ (void)h; (void)t; strncat(uart_out, (const char *)d, n); uart_count++; return HAL_OK; }
void HAL_Delay(uint32_t ms) { (void)ms; }

/* LCD model: lcd_clear() blanks every row and homes the cursor; writes
   outside the visible area are dropped. */
void lcd_clear(void)
{
	memset(screen, ' ', sizeof screen);
	for (int r = 0; r < SIL_LCD_ROWS; r++) screen[r][SIL_LCD_COLS] = 0;
	cur_r = cur_c = 0;
}
void lcd_put_cur(int r, int c) { cur_r = r; cur_c = c; }
void lcd_send_data(char ch) { if (cur_r < SIL_LCD_ROWS && cur_c < SIL_LCD_COLS) screen[cur_r][cur_c] = ch; cur_c++; }
void lcd_send_string(char *s) { while (*s) lcd_send_data(*s++); }
void lcd_send_cmd(char c) { (void)c; }
void lcd_init(void) { lcd_clear(); }

MFRC522_Status_t MFRC522_Check(uint8_t *id)
{
	if (!card_present) return MI_ERR;
	memcpy(id, card_uid, 4);
	id[4] = id[0] ^ id[1] ^ id[2] ^ id[3];
	return MI_OK;
}
void MFRC522_Init(void) {}

void trace_init(void) {}
uint32_t trace_now_us(void) { return fake_us; }
void trace_stat_add_value(trace_stat_t *s, uint32_t v) { s->count++; s->last_us = v; s->sum_us += v; if (v > s->max_us) s->max_us = v; }
void trace_stat_add(trace_stat_t *s, uint32_t start) { trace_stat_add_value(s, fake_us - start); }
void trace_stat_take(trace_stat_t *s, trace_summary_t *o) { o->n = s->count; o->last_us = s->last_us; o->avg_us = 0; o->max_us = s->max_us; s->count = 0; s->sum_us = 0; s->max_us = 0; }
void trace_summary_print(const char *n, const trace_summary_t *s) { (void)n; (void)s; }

void sched_post_from_isr(const app_event_t *e) { posted = *e; posted_count++; }
void sched_run(void) {}
void app_uart_start_rx(void) {}
