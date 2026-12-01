/* Host (SIL) test of app.c: real app/buzzer/lcd_util code, mocked HAL and LCD. */
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "app.h"
#include "defines.h"
#include "i2c-lcd.h"

extern char uart_out[256];
extern char screen[2][17];
extern app_event_t posted;
extern int posted_count;
extern uint8_t card_uid[4];
extern int card_present;

static int failures, checks;
static uint32_t now;

#define LED(p) ((mock_gpiod.ODR & (p)) != 0)
#define BUZ    ((BUZZER_PORT->ODR & BUZZER_PIN) != 0)

static void check(int ok, const char *what)
{
	checks++;
	if (!ok) {
		failures++;
		printf("FAIL: %s | LCD[%s][%s] uart[%s] leds=%04lx\n", what, screen[0], screen[1],
				uart_out, (unsigned long) mock_gpiod.ODR);
	}
}

static int row(int r, const char *text)
{
	char want[17];
	snprintf(want, sizeof want, "%-16s", text);
	return strncmp(screen[r], want, 16) == 0;
}

static void tick_until(uint32_t t) { while (now < t) { now += 10; app_tick(now); } }

static void rx(const char *s)
{
	posted_count = 0;
	for (const char *p = s; *p; p++) app_uart_rx_isr((uint8_t) *p);
	if (posted_count) app_handle_event(&posted, now);
}

static void card(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
	app_event_t ev;
	card_uid[0] = a; card_uid[1] = b; card_uid[2] = c; card_uid[3] = d;
	card_present = 1;
	if (app_rfid_poll(&ev)) app_handle_event(&ev, now);
	card_present = 0;
}

static void button(void)
{
	posted_count = 0;
	app_button_isr();
	if (posted_count) app_handle_event(&posted, now);
}

static void heartbeat(void) { rx("H|STM32PY\n"); }

static int poll_blocked(void)
{
	app_event_t ev;
	card_present = 1;
	int got = app_rfid_poll(&ev);
	card_present = 0;
	return got == 0;
}

int main(void)
{
	/* 1. start: waiting message, orange LED, countdown 9..0 */
	lcd_clear();
	now = 1000;
	app_start(now);
	app_tick(now);
	check(row(0, "Waiting for") && row(1, "Serial connect 9"), "pending screen shows 9");
	check(LED(SERIAL_PENDING_LED_PIN) && !LED(SERIAL_ERR_LED_PIN), "orange LED while pending");
	tick_until(2000);
	check(screen[1][15] == '8', "countdown 8 after 1 s");
	check(poll_blocked(), "no card polling while pending");
	rx("X|whatever\n");
	check(row(0, "Waiting for"), "non-heartbeat ignored while pending");

	/* 2. heartbeat -> OK, serial OK beep pattern 50 on / 100 off / 100 on */
	heartbeat();
	check(row(0, "RFID Mode: READ") && row(1, "Put your card"), "OK shows READ mode");
	check(LED(RFID_READ_LED_PIN) && !LED(SERIAL_PENDING_LED_PIN), "green LED in READ");
	check(BUZ, "serial OK beep starts");
	uint32_t b0 = now;
	tick_until(b0 + 50);  check(!BUZ, "beep off after 50 ms");
	tick_until(b0 + 150); check(BUZ, "second beep after 100 ms off");
	tick_until(b0 + 250); check(!BUZ, "serial OK pattern done");

	/* 3. card in READ mode, duplicate filter */
	uart_out[0] = 0;
	card(0x11, 0x22, 0x33, 0x44);
	check(strcmp(uart_out, "0 11 22 33 44\n") == 0, "READ card sent with newline");
	uart_out[0] = 0;
	card(0x11, 0x22, 0x33, 0x44);
	check(uart_out[0] == 0, "same card not sent twice");

	/* 4. server responses, 3 s message time */
	heartbeat();
	rx("R|Nhat-1\n");
	check(row(0, "Nhat") && row(1, "1"), "R|name-id shown on two lines");
	check(BUZ, "beep on read response");
	uint32_t shown = now;
	tick_until(shown + 2000);
	heartbeat();
	tick_until(shown + 3000);
	check(row(0, "Nhat"), "message kept for 3 s");
	tick_until(shown + 3020);
	check(row(0, "RFID Mode: READ"), "mode message back after 3 s");
	rx("R|ERR\n");
	check(row(0, "Provided UID") && row(1, "Not found!"), "R|ERR");
	rx("R|nodash\n");
	check(row(0, "Wrong message"), "R| without dash");
	rx("Q|junk\n");
	check(row(0, "Wrong message"), "unknown code ignored");

	/* 5. mode button with 200 ms debounce */
	heartbeat();
	button();
	check(row(0, "RFID Mode: SAVE") && LED(RFID_SAVE_LED_PIN) && !LED(RFID_READ_LED_PIN), "button -> SAVE");
	now += 50;
	button();
	check(row(0, "RFID Mode: SAVE"), "second press within 200 ms ignored");
	uart_out[0] = 0;
	card(0x11, 0x22, 0x33, 0x44);
	check(strcmp(uart_out, "1 11 22 33 44\n") == 0, "same card sent again after mode change, SAVE prefix");
	rx("S|OK\n");
	check(row(0, "UID Saved:") && row(1, "11 22 33 44"), "S|OK shows scanned UID");
	rx("S|DUP\n");
	check(row(0, "Provided UID") && row(1, "Already saved!"), "S|DUP");
	rx("S|ERR\n");
	check(row(0, "Something went"), "S|ERR");
	now += 300;
	button();
	check(row(0, "RFID Mode: READ"), "button back to READ after debounce");

	/* 6. UART line assembly: overflow hands over 31 characters */
	posted_count = 0;
	for (int i = 0; i < 31; i++) app_uart_rx_isr('A');
	app_uart_rx_isr('B'); /* buffer full: line handed over, this byte dropped */
	check(posted_count == 1 && strlen(posted.data.line) == 31 && posted.data.line[30] == 'A',
			"full buffer -> one 31-char line");
	app_uart_rx_isr('\n'); /* empty line, ignored by the app */

	/* 7. heartbeat timeout -> ERR, blinking red, inputs ignored */
	heartbeat();
	uint32_t hb = now;
	tick_until(hb + 6000);
	check(row(0, "RFID Mode: READ"), "no error at exactly 6 s");
	tick_until(hb + 6010);
	check(row(0, "Serial FAILED") && row(1, "Press reset btn!"), "error after 6 s without heartbeat");
	check(LED(SERIAL_ERR_LED_PIN) && !LED(RFID_READ_LED_PIN), "red LED on error");
	int red = LED(SERIAL_ERR_LED_PIN);
	tick_until(now + 300);
	check(LED(SERIAL_ERR_LED_PIN) != red, "red LED blinks every 300 ms");
	heartbeat();
	rx("R|Nhat-1\n");
	button();
	check(row(0, "Serial FAILED"), "error state is final until reset");
	check(poll_blocked(), "no card polling in error");

	/* 8. startup timeout -> ERR */
	app_start(now);
	uint32_t s = now;
	tick_until(s + 9990);
	check(row(0, "Waiting for") && screen[1][15] == '0', "countdown reaches 0");
	tick_until(s + 10000);
	check(row(0, "Serial FAILED"), "error after 10 s without heartbeat");

	printf("%d checks, %d failures\n", checks, failures);
	return failures != 0;
}
