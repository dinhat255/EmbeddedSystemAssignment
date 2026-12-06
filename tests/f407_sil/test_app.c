/* Host (SIL) test of app.c: real app/buzzer/lcd_util code, mocked HAL and LCD. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "app.h"
#include "app_config.h"
#include "defines.h"
#include "i2c-lcd.h"
#include "lcd_util.h"
#include "buzzer_util.h"
#ifndef BUZZ_OK_FIRST_MS
#define BUZZ_OK_FIRST_MS 50U
#define BUZZ_OK_GAP_MS 100U
#define BUZZ_OK_LAST_MS 100U
#endif

extern char uart_out[256];
#ifndef SIL_LCD_ROWS
#define SIL_LCD_ROWS 2
#define SIL_LCD_COLS 16
#endif
extern char screen[SIL_LCD_ROWS][SIL_LCD_COLS + 1];
extern app_event_t posted;
extern int posted_count;
extern uint8_t card_uid[4];
extern int card_present;

static int failures, checks;
static uint32_t now;

#define LED(p) ((STM_LED_PORT->ODR & (p)) != 0)
#define BUZ    ((BUZZER_PORT->ODR & BUZZER_PIN) != 0)

static void check(int ok, const char *what)
{
	checks++;
	if (ok && !getenv("SIL_QUIET")) printf("PASS: %s\n", what);
	if (!ok) {
		failures++;
		printf("FAIL: %s | LCD[%s][%s] uart[%s] leds=%04lx\n", what, screen[0], screen[1],
				uart_out, (unsigned long) STM_LED_PORT->ODR);
	}
}

static int row(int r, const char *text)
{
	char want[SIL_LCD_COLS + 1];
	snprintf(want, sizeof want, "%-*s", SIL_LCD_COLS, text);
	return strncmp(screen[r], want, SIL_LCD_COLS) == 0;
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
	button();
	check(row(0, "Waiting for") && LED(SERIAL_PENDING_LED_PIN) && !BUZ, "button ignored while pending");

	/* 2. heartbeat -> OK (mode still READ), serial OK tone */
	heartbeat();
	check(row(0, "RFID Mode: READ") && row(1, "Put your card"), "OK shows READ mode");
	check(LED(RFID_READ_LED_PIN) && !LED(SERIAL_PENDING_LED_PIN), "green LED in READ");
	check(BUZ, "serial OK beep starts");
	uint32_t b0 = now;
#ifdef BUZZ_SINGLE_SUCCESS
    tick_until(b0 + 170); check(BUZ, "connection tone remains on before 180 ms");
    tick_until(b0 + 180); check(!BUZ, "connection tone ends at 180 ms");
#else
	tick_until(b0 + BUZZ_OK_FIRST_MS); check(!BUZ, "first beep ends");
	tick_until(b0 + BUZZ_OK_FIRST_MS + BUZZ_OK_GAP_MS); check(BUZ, "second beep after gap");
	tick_until(b0 + BUZZ_OK_FIRST_MS + BUZZ_OK_GAP_MS + BUZZ_OK_LAST_MS); check(!BUZ, "serial OK pattern done");
#endif

	/* 3. card in READ mode, duplicate filter */
	uart_out[0] = 0;
	card(0x11, 0x22, 0x33, 0x44);
	check(strcmp(uart_out, "0 11 22 33 44\n") == 0, "READ card sent with newline");
	uart_out[0] = 0;
	card(0x11, 0x22, 0x33, 0x44);
	check(uart_out[0] == 0, "same card not sent twice");

	/* 4. server responses, 3 s message time */
	heartbeat();
	rx("R|Nguyen Minh Nhat-2319001\n");
	check(row(0, "Nguyen Minh Nhat") && row(1, "2319001"), "R|name-id shown on two lines");
	check(BUZ, "beep on read response");
	uint32_t shown = now;
	tick_until(shown + 2000);
	heartbeat();
	tick_until(shown + 3000);
	check(row(0, "Nguyen Minh Nhat"), "message kept for 3 s");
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
#ifdef APP_BUTTON_COOLDOWN_MS
    now += 250;
    button();
    check(LED(RFID_SAVE_LED_PIN) && !LED(RFID_READ_LED_PIN), "rapid repeat at 300 ms is ignored");
    now += 200;
#else
    now += 300;
#endif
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
	rx("R|Nguyen Minh Nhat-2319001\n");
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

#if SIL_LCD_ROWS == 4
	/* 9. 20x4 LCD (F407): boot screen on rows 0, 1, 3; a 20-character name fits one row */
	lcd_clear();
	printWelcomeMessage();
	check(row(0, "  RFID ATTENDANCE") && row(1, "      GROUP 25") && row(2, "")
			&& row(3, "    Starting..."), "boot screen centred on rows 0, 1 and 3 of the 20x4 LCD");
	app_start(now);
	heartbeat();
	rx("R|Nguyen Thi Thanh Mai-2312345\n");
	check(row(0, "Nguyen Thi Thanh Mai") && row(1, "2312345"), "20-character name shown in full on one row");
	check(row(2, "") && row(3, ""), "rows 2 and 3 stay blank after a server response");
#endif

#ifdef BUZZ_PRESERVE_LATE_STEPS
    /* Drain application notifications before isolated buzzer checks. */
    for (unsigned i = 0; i < 20; ++i) buzzer_update(now + (i + 1) * 1000U);
    extern uint16_t mock_buzzer_hz;
#ifdef BUZZ_LONG_SUCCESS
    buzzer_play(BUZZ_BEEP, 0);
    check(BUZ, "registered card starts long tone");
    buzzer_update(BUZZ_LONG_MS - 1); check(BUZ, "registered card tone still on");
    buzzer_update(BUZZ_LONG_MS); check(!BUZ, "registered card tone ends");
    buzzer_update(BUZZ_LONG_MS + 900); check(!BUZ, "registered card has one tone");
    const buzzer_pattern_t single[] = {BUZZ_BUTTON, BUZZ_SAVED, BUZZ_SERIAL_OK};
#else
    const buzzer_pattern_t single[] = {BUZZ_BEEP, BUZZ_BUTTON, BUZZ_SAVED, BUZZ_SERIAL_OK};
#endif
    for (unsigned i = 0; i < sizeof(single)/sizeof(single[0]); ++i) {
        buzzer_play(single[i], 0);
        check(BUZ && mock_buzzer_hz == 3000, "success starts high tone");
        buzzer_update(179); check(BUZ, "success lasts 180 ms");
        buzzer_update(180); check(!BUZ, "success ends after one tone");
        buzzer_update(900); check(!BUZ, "success has no extra tones");
    }
    const buzzer_pattern_t triple[] = {BUZZ_SERIAL_ERR, BUZZ_NOT_FOUND, BUZZ_DUPLICATE};
    for (unsigned i = 0; i < sizeof(triple)/sizeof(triple[0]); ++i) {
        buzzer_play(triple[i], 0);
        check(BUZ && mock_buzzer_hz == 3000, "alert starts high tone");
        for (unsigned step = 1; step <= 5; ++step) {
            buzzer_update(step * 180);
            check(BUZ == (step < 5 && step % 2 == 0), "alert has three 180 ms tones with gaps");
        }
    }
    buzzer_play(BUZZ_NOT_FOUND, 1000);
    buzzer_update(1600); check(!BUZ, "late poll preserves first gap");
    buzzer_update(1779); check(!BUZ, "late gap lasts full 180 ms");
    buzzer_update(1780); check(BUZ, "late second tone is preserved");
    buzzer_update(1960); check(!BUZ, "late second tone ends");
    buzzer_update(2140); check(BUZ, "late third tone is preserved");
    buzzer_update(2320); check(!BUZ, "late triple alert finishes");
    buzzer_play(BUZZ_BUTTON, 0xfffffff0U); /* short single tone */
    buzzer_update((uint32_t)(0xfffffff0U + BUZZ_SHORT_MS));
    check(!BUZ, "beep ends across tick wrap");
    buzzer_play(BUZZ_NOT_FOUND, 1000);
    buzzer_update(1180);
    buzzer_update(1360);
    buzzer_play(BUZZ_BUTTON, 1400);
    buzzer_update(1540); check(!BUZ, "button cannot truncate alert into a single tone");
    buzzer_update(1720); check(BUZ, "third alert tone survives a button event");
    buzzer_update(1900); check(!BUZ, "third alert tone completes");
    buzzer_update(2079); check(!BUZ, "queued button waits for separator gap");
    buzzer_update(2080); check(BUZ, "queued button plays after complete alert");
    buzzer_update(2260); check(!BUZ, "queued button finishes after 180 ms");
#endif

	printf("%d checks, %d failures\n", checks, failures);
	return failures != 0;
}
