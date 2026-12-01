/*
 * app.h - RFID attendance application logic, independent of the scheduler.
 *
 * Inputs arrive as events. ISRs only build events (app_uart_rx_isr,
 * app_button_isr) and hand them to the scheduler; all state, the LCD, the
 * LEDs, the buzzer and UART transmission are touched only by
 * app_handle_event() and app_tick(), which always run in one context
 * (the super loop, or the UI task under FreeRTOS).
 */

#ifndef APP_H
#define APP_H

#include <stdint.h>
#include "defines.h"
#include "trace.h"

typedef enum {
	APP_EV_LINE,   /* a complete line from the serial server */
	APP_EV_CARD,   /* a card UID read by the RC522 */
	APP_EV_BUTTON  /* the mode button was pressed */
} app_event_type_t;

typedef struct {
	app_event_type_t type;
	uint32_t t_us; /* trace timestamp when the event was created */
	union {
		char line[MAX_RX_BUFFER_SIZE];
		uint8_t uid[4];
	} data;
} app_event_t;

/* Enter the "waiting for serial" state. Call once, from the app context. */
void app_start(uint32_t now_ms);
void app_handle_event(app_event_t *event, uint32_t now_ms);
/* Timeouts, buzzer, LED blinking. Call every APP_TICK_MS from the app context. */
void app_tick(uint32_t now_ms);

/* Poll the reader once; returns 1 and fills event when a card was read.
 * Safe to call from a different context than app_handle_event(). */
int app_rfid_poll(app_event_t *event);

/* Called from interrupt handlers. */
void app_uart_rx_isr(uint8_t byte);
void app_button_isr(void);

/* Latencies of the last report window. Watch it with Live Expressions. */
typedef struct {
	uint32_t window;             /* report number, increases every period */
	uint32_t serial_status;      /* 0 PENDING, 1 OK, 2 ERR */
	uint32_t rfid_mode;          /* 0 READ, 1 SAVE */
	trace_summary_t resp_lcd;    /* "R|"/"S|" line received -> LCD updated */
	trace_summary_t heartbeat;   /* "H|" line received -> handled */
	trace_summary_t card_uart;   /* card read -> UID sent over UART */
	trace_summary_t button;      /* button interrupt -> mode changed */
	trace_summary_t rfid_poll;   /* one MFRC522_Check() */
} app_report_t;

extern app_report_t g_app_report;

/* Close the report window: fill g_app_report, print it, reset the stats. */
void app_report(void);

/* Provided by the scheduler (sched_superloop.c or sched_rtos.c). */
void sched_run(void);
void sched_post_from_isr(const app_event_t *event);

/* Provided by main.c: start interrupt-driven UART reception. */
void app_uart_start_rx(void);

#endif /* APP_H */
