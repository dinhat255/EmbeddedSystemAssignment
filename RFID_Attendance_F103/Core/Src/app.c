/*
 * app.c - RFID attendance application logic.
 *
 * Serial link states:
 *   PENDING  waiting up to 10 s for the first heartbeat (countdown on the LCD)
 *   OK       cards are read and sent; heartbeat must arrive every 6 s
 *   ERR      link lost or never established; red LED blinks until reset
 */

#include <stdio.h>
#include <string.h>
#include "main.h"
#include "app.h"
#include "app_config.h"
#include "buzzer_util.h"
#include "lcd_util.h"
#include "MFRC522.h"
#include "trace.h"

#define HEARTBEAT_CODE      "STM32PY"
#define STARTUP_WAIT_MS     10000U
#define ERROR_BLINK_MS      300U
#define BUTTON_DEBOUNCE_MS  APP_BUTTON_COOLDOWN_MS
#define UID_TEXT_LEN        12U /* "AA BB CC DD" + NUL */

extern UART_HandleTypeDef huart2;

/* ---- State owned by the app context ----------------------------------- */
static SERIAL_Status serial_status = SERIAL_PENDING;
static RFID_Mode rfid_mode = RFID_READ;
static uint32_t pending_since_ms;
static int countdown_shown;
static uint32_t last_heartbeat_ms;
static uint32_t lcd_message_ms;
static uint8_t lcd_message_active;
static uint32_t last_blink_ms;
static uint32_t last_button_ms;
static uint8_t button_seen;
static char scanned_uid[UID_TEXT_LEN]; /* last card read, shown after "S|OK" */
static char sent_uid[UID_TEXT_LEN];    /* last card sent, repeats are ignored */

/* Written only by the app context, read by the RFID poller. */
static volatile uint8_t scanning_enabled;

/* ---- State owned by the UART interrupt -------------------------------- */
static char rx_line[MAX_RX_BUFFER_SIZE];
static uint8_t rx_length;

/* ---- Statistics ------------------------------------------------------- */
static trace_stat_t stat_response; /* "R|"/"S|" line received -> LCD updated */
static trace_stat_t stat_heartbeat;/* "H|" line received -> handled          */
static trace_stat_t stat_card;     /* card read -> UID sent over UART        */
static trace_stat_t stat_button;   /* button interrupt -> LEDs and LCD done  */
static trace_stat_t stat_rfid_poll;/* duration of one MFRC522_Check()        */

/* ---- Outputs ---------------------------------------------------------- */
static void leds_show(uint16_t pins_on)
{
	HAL_GPIO_WritePin(STM_LED_PORT, RFID_READ_LED_PIN | RFID_SAVE_LED_PIN |
			SERIAL_PENDING_LED_PIN | SERIAL_ERR_LED_PIN, GPIO_PIN_RESET);
	if (pins_on != 0U) {
		HAL_GPIO_WritePin(STM_LED_PORT, pins_on, GPIO_PIN_SET);
	}
}

static uint16_t mode_led(void)
{
	return (rfid_mode == RFID_SAVE) ? RFID_SAVE_LED_PIN : RFID_READ_LED_PIN;
}

static void show_message(uint32_t now_ms)
{
	lcd_message_active = 1;
	lcd_message_ms = now_ms;
}

/* ---- State changes ---------------------------------------------------- */
static void enter_pending(uint32_t now_ms)
{
	serial_status = SERIAL_PENDING;
	scanning_enabled = 0;
	leds_show(SERIAL_PENDING_LED_PIN);
	printSerialWaitingMessage();
	pending_since_ms = now_ms;
	countdown_shown = -1;
}

static void enter_ok(uint32_t now_ms)
{
	serial_status = SERIAL_OK;
	last_heartbeat_ms = now_ms;
	lcd_message_active = 0;
	leds_show(mode_led());
	printRfidModeMessage(rfid_mode);
	buzzer_play(BUZZ_SERIAL_OK, now_ms);
	scanning_enabled = 1;
}

static void enter_error(uint32_t now_ms)
{
	serial_status = SERIAL_ERR;
	scanning_enabled = 0;
	sent_uid[0] = '\0';
	leds_show(SERIAL_ERR_LED_PIN);
	printSerialErrorMessage();
	buzzer_play(BUZZ_SERIAL_ERR, now_ms);
	last_blink_ms = now_ms;
}

/* ---- Event handlers --------------------------------------------------- */
static void handle_line(char *line, uint32_t t_us, uint32_t now_ms)
{
	if (line[0] == '\0' || line[1] != '|') {
		return; /* not "CODE|DATA" */
	}
	const char code = line[0];
	char *msg = &line[2];

	if (serial_status == SERIAL_PENDING) {
		if (code == 'H' && strcmp(msg, HEARTBEAT_CODE) == 0) {
			enter_ok(now_ms);
		}
		return;
	}
	if (serial_status != SERIAL_OK) {
		return;
	}

	switch (code) {
	case 'H':
		if (strcmp(msg, HEARTBEAT_CODE) == 0) {
			last_heartbeat_ms = now_ms;
			trace_stat_add(&stat_heartbeat, t_us);
		}
		return;
	case 'R':
		if (strcmp(msg, "ERR") == 0) {
			printUserNotFound();
			buzzer_play(BUZZ_NOT_FOUND, now_ms);
		} else {
			printSerialReadResponse(msg);
			buzzer_play(BUZZ_BEEP, now_ms);
		}
		break;
	case 'S':
		if (strcmp(msg, "OK") == 0) {
			printSerialSavedUID(scanned_uid);
			buzzer_play(BUZZ_SAVED, now_ms);
		} else if (strcmp(msg, "DUP") == 0) {
			printDuplicateSave();
			buzzer_play(BUZZ_DUPLICATE, now_ms);
		} else {
			printSavingWentWrong();
			buzzer_play(BUZZ_SERIAL_ERR, now_ms);
		}
		break;
	default:
		return;
	}
	show_message(now_ms);
	trace_stat_add(&stat_response, t_us);
}

static void handle_card(const uint8_t uid[4], uint32_t t_us)
{
	char request[UID_TEXT_LEN + 3]; /* "0 " + UID + "\n" */

	if (serial_status != SERIAL_OK) {
		return;
	}
	snprintf(scanned_uid, sizeof(scanned_uid), "%02X %02X %02X %02X",
			uid[0], uid[1], uid[2], uid[3]);
	if (strcmp(scanned_uid, sent_uid) == 0) {
		return; /* same card as last time: ignore until another card or mode change */
	}
	strcpy(sent_uid, scanned_uid);

	int length = snprintf(request, sizeof(request), "%c %s\n",
			(rfid_mode == RFID_READ) ? '0' : '1', scanned_uid);
	HAL_UART_Transmit(&huart2, (uint8_t*) request, (uint16_t) length, 100);
	trace_stat_add(&stat_card, t_us);
}

static void handle_button(uint32_t t_us, uint32_t now_ms)
{
	if (serial_status != SERIAL_OK) {
		return;
	}
	if (button_seen && (now_ms - last_button_ms) < BUTTON_DEBOUNCE_MS) {
		return;
	}
	button_seen = 1;
	last_button_ms = now_ms;

	rfid_mode = (rfid_mode == RFID_READ) ? RFID_SAVE : RFID_READ;
	sent_uid[0] = '\0';
	leds_show(mode_led());
	printRfidModeMessage(rfid_mode);
	lcd_message_active = 0;
	buzzer_play(BUZZ_BUTTON, now_ms);
	trace_stat_add(&stat_button, t_us);
}

/* ---- Public API ------------------------------------------------------- */
void app_start(uint32_t now_ms)
{
	enter_pending(now_ms);
}

void app_handle_event(app_event_t *event, uint32_t now_ms)
{
	switch (event->type) {
	case APP_EV_LINE:
		handle_line(event->data.line, event->t_us, now_ms);
		break;
	case APP_EV_CARD:
		handle_card(event->data.uid, event->t_us);
		break;
	case APP_EV_BUTTON:
		handle_button(event->t_us, now_ms);
		break;
	}
}

void app_tick(uint32_t now_ms)
{
	buzzer_update(now_ms);

	switch (serial_status) {
	case SERIAL_PENDING: {
		uint32_t waited = now_ms - pending_since_ms;
		if (waited >= STARTUP_WAIT_MS) {
			enter_error(now_ms);
			break;
		}
		int remaining = 9 - (int) (waited / 1000U);
		if (remaining != countdown_shown) {
			printSerialWaitingTimer((uint8_t) remaining);
			countdown_shown = remaining;
		}
		break;
	}
	case SERIAL_OK:
		if (now_ms - last_heartbeat_ms > HEARTBEAT_TIMEOUT_MS) {
			enter_error(now_ms);
		} else if (lcd_message_active && now_ms - lcd_message_ms > LCD_MESSAGE_TIME_MS) {
			printRfidModeMessage(rfid_mode);
			lcd_message_active = 0;
		}
		break;
	case SERIAL_ERR:
		if (now_ms - last_blink_ms >= ERROR_BLINK_MS) {
			HAL_GPIO_TogglePin(STM_LED_PORT, SERIAL_ERR_LED_PIN);
			last_blink_ms = now_ms;
		}
		break;
	}
}

int app_rfid_poll(app_event_t *event)
{
	uint8_t uid[5] = { 0 };

	if (!scanning_enabled) {
		return 0;
	}
	uint32_t start_us = trace_now_us();
	MFRC522_Status_t status = MFRC522_Check(uid);
	trace_stat_add(&stat_rfid_poll, start_us);
	if (status != MI_OK) {
		return 0;
	}
	event->type = APP_EV_CARD;
	event->t_us = trace_now_us();
	memcpy(event->data.uid, uid, 4);
	return 1;
}

void app_uart_rx_isr(uint8_t byte)
{
	if (byte != '\n' && rx_length < MAX_RX_BUFFER_SIZE - 1U) {
		rx_line[rx_length++] = (char) byte;
		return;
	}
	/* End of line, or the buffer is full: hand over what we have. */
	app_event_t event;
	event.type = APP_EV_LINE;
	event.t_us = trace_now_us();
	memcpy(event.data.line, rx_line, rx_length);
	event.data.line[rx_length] = '\0';
	rx_length = 0;
	sched_post_from_isr(&event);
}

void app_button_isr(void)
{
	app_event_t event;
	event.type = APP_EV_BUTTON;
	event.t_us = trace_now_us();
	sched_post_from_isr(&event);
}

app_report_t g_app_report;

void app_report(void)
{
	static const char *const STATUS_TEXT[] = { "PENDING", "OK", "ERR" };
	app_report_t *r = &g_app_report;

	r->window++;
	r->serial_status = (uint32_t) serial_status;
	r->rfid_mode = (uint32_t) rfid_mode;
	trace_stat_take(&stat_response, &r->resp_lcd);
	trace_stat_take(&stat_heartbeat, &r->heartbeat);
	trace_stat_take(&stat_card, &r->card_uart);
	trace_stat_take(&stat_button, &r->button);
	trace_stat_take(&stat_rfid_poll, &r->rfid_poll);

	printf("[APP] serial=%s mode=%s\n", STATUS_TEXT[serial_status],
			rfid_mode == RFID_READ ? "READ" : "SAVE");
	trace_summary_print("resp->lcd", &r->resp_lcd);
	trace_summary_print("heartbeat", &r->heartbeat);
	trace_summary_print("card->uart", &r->card_uart);
	trace_summary_print("button", &r->button);
	trace_summary_print("rfid_poll", &r->rfid_poll);
}
