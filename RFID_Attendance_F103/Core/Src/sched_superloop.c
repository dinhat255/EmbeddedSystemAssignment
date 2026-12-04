/*
 * sched_superloop.c - periodic round-robin with interrupts (APP_USE_RTOS = 0).
 *
 * Interrupts only queue events. Every APP_TICK_MS the loop runs, in order:
 *   1. events queued by the UART and button interrupts
 *   2. the RC522 poll, when its APP_RFID_PERIOD_MS slot is due
 *   3. app_tick(): timeouts, buzzer, LEDs
 * and waits until the next period. It measures how late each cycle
 * starts against the ideal 10 ms grid (drift), how long the body runs, and
 * how many periods were overrun.
 */

#include "app_config.h"

#if !APP_USE_RTOS

#include <stdio.h>
#include "main.h"
#include "app.h"
#include "trace.h"

#define TICK_US      (APP_TICK_MS * 1000U)
#define RFID_US      (APP_RFID_PERIOD_MS * 1000U)
#define QUEUE_LENGTH 8U

/* ---- Event queue: written by two interrupts, read by the loop --------- */
static app_event_t queue[QUEUE_LENGTH];
static volatile uint8_t queue_head; /* next slot to write (interrupts) */
static volatile uint8_t queue_tail; /* next slot to read (loop)        */
static volatile uint32_t queue_dropped;

void sched_post_from_isr(const app_event_t *event)
{
	/* The UART interrupt can preempt the button interrupt, so the two
	   producers must not interleave: keep this section short and masked. */
	uint32_t primask = __get_PRIMASK();
	__disable_irq();
	uint8_t head = queue_head;
	uint8_t next = (uint8_t) ((head + 1U) % QUEUE_LENGTH);
	if (next == queue_tail) {
		queue_dropped++;
	} else {
		queue[head] = *event;
		queue_head = next;
	}
	__set_PRIMASK(primask);
}

static int queue_pop(app_event_t *event)
{
	uint8_t tail = queue_tail;
	if (tail == queue_head) {
		return 0;
	}
	*event = queue[tail];
	__DMB(); /* finish reading the slot before giving it back */
	queue_tail = (uint8_t) ((tail + 1U) % QUEUE_LENGTH);
	return 1;
}

/* ---- Loop statistics -------------------------------------------------- */
static trace_stat_t stat_lateness;  /* cycle start - ideal start          */
static trace_stat_t stat_body;      /* time spent in steps 1-3            */
static trace_stat_t stat_rfid_late; /* RC522 poll start - ideal poll time */
static uint32_t overruns;           /* body ended after the next start    */
static uint32_t busy_us;
static uint32_t window_start_us;

/* Last report window. Watch it with Live Expressions. */
typedef struct {
	uint32_t cpu_permille;      /* busy time / window, 1000 = 100 % */
	uint32_t overruns;          /* cycles whose body passed the next start */
	uint32_t dropped;           /* events lost because the queue was full */
	trace_summary_t cycle_late; /* cycle start - ideal 10 ms grid (drift) */
	trace_summary_t cycle_body; /* body time; max is the measured WCET */
	trace_summary_t rfid_late;  /* RC522 poll start - ideal 100 ms grid */
} superloop_report_t;

superloop_report_t g_sched_report;

static void print_report(uint32_t now_us)
{
	superloop_report_t *r = &g_sched_report;
	uint32_t window = now_us - window_start_us;

	r->cpu_permille = window ? (uint32_t) (((uint64_t) busy_us * 1000U) / window) : 0U;
	r->overruns = overruns;
	r->dropped = queue_dropped;
	trace_stat_take(&stat_lateness, &r->cycle_late);
	trace_stat_take(&stat_body, &r->cycle_body);
	trace_stat_take(&stat_rfid_late, &r->rfid_late);

	printf("[SUPERLOOP] t=%lu ms cpu=%lu.%lu%% overruns=%lu dropped=%lu\n",
			(unsigned long) HAL_GetTick(), (unsigned long) (r->cpu_permille / 10U),
			(unsigned long) (r->cpu_permille % 10U), (unsigned long) r->overruns,
			(unsigned long) r->dropped);
	trace_summary_print("cycle_late", &r->cycle_late);
	trace_summary_print("cycle_body", &r->cycle_body);
	trace_summary_print("rfid_late", &r->rfid_late);
	app_report();
	overruns = 0;
	busy_us = 0;
	window_start_us = now_us;
}

void sched_run(void)
{
	app_event_t event;
	uint32_t next_us = trace_now_us();
	uint32_t next_rfid_us = next_us;
	uint32_t next_report_ms = HAL_GetTick() + APP_REPORT_PERIOD_MS;

	window_start_us = next_us;
	app_start(HAL_GetTick());
	app_uart_start_rx();

	for (;;) {
		/* DWT measures active core cycles on F103. Keep the core awake
		   while waiting so the scheduling clock also advances when idle. */
		while ((int32_t) (trace_now_us() - next_us) < 0) {
			__NOP();
		}

		uint32_t start_us = trace_now_us();
		trace_stat_add_value(&stat_lateness, start_us - next_us);

		/* 1. events from interrupts */
		while (queue_pop(&event)) {
			app_handle_event(&event, HAL_GetTick());
		}

		/* 2. card reader, every APP_RFID_PERIOD_MS */
		if ((int32_t) (start_us - next_rfid_us) >= 0) {
			trace_stat_add_value(&stat_rfid_late, start_us - next_rfid_us);
			next_rfid_us += RFID_US;
			if (app_rfid_poll(&event)) {
				app_handle_event(&event, HAL_GetTick());
			}
		}

		/* 3. timeouts, buzzer, LEDs */
		app_tick(HAL_GetTick());

		uint32_t end_us = trace_now_us();
		trace_stat_add_value(&stat_body, end_us - start_us);
		busy_us += end_us - start_us;

		/* Keep the 10 ms grid. If the body overran, skip the missed slots
		   instead of running them back to back. */
		next_us += TICK_US;
		if ((int32_t) (end_us - next_us) >= 0) {
			overruns++;
			do {
				next_us += TICK_US;
			} while ((int32_t) (end_us - next_us) >= 0);
		}
		if ((int32_t) (end_us - next_rfid_us) >= (int32_t) RFID_US) {
			next_rfid_us = end_us; /* fell more than a whole period behind */
		}

		if ((int32_t) (HAL_GetTick() - next_report_ms) >= 0) {
			next_report_ms += APP_REPORT_PERIOD_MS;
			print_report(trace_now_us());
		}
	}
}

#endif /* !APP_USE_RTOS */
