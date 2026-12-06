/*
 * sched_rtos.c - FreeRTOS scheduler (APP_USE_RTOS = 1).
 *
 *   UI task   (priority 3)  owns the application: waits on the event queue
 *                           with a APP_TICK_MS timeout, then runs app_tick().
 *   RFID task (priority 2)  polls the RC522 every APP_RFID_PERIOD_MS with
 *                           vTaskDelayUntil() and queues card events.
 *   STAT task (priority 1)  prints the statistics every APP_REPORT_PERIOD_MS,
 *                           below the real work so printing never delays it.
 *   Idle task (priority 0)  sleeps with WFI.
 *
 * The UART and button interrupts queue events with xQueueSendFromISR(), so a
 * server response wakes the UI task immediately and preempts the RFID task.
 * Only the UI task touches the LCD, LEDs, buzzer and UART TX: no mutex needed.
 */

#include "app_config.h"

#if APP_USE_RTOS

#include <stdio.h>
#include <string.h>
#include "main.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "app.h"
#include "trace.h"

#define QUEUE_LENGTH     8U
#define UI_STACK_WORDS   512U
#define RFID_STACK_WORDS 256U
#define STAT_STACK_WORDS 384U
#define UI_PRIORITY      3U
#define RFID_PRIORITY    2U
#define STAT_PRIORITY    1U
#define MAX_TASKS        5U

static QueueHandle_t event_queue;
static volatile uint32_t queue_dropped;
static trace_stat_t stat_rfid_late; /* RFID task wake-up - ideal time */

void sched_post_from_isr(const app_event_t *event)
{
	BaseType_t higher_priority_woken = pdFALSE;

	if (event_queue == NULL) {
		return; /* interrupt before sched_run() created the queue */
	}
	if (xQueueSendFromISR(event_queue, event, &higher_priority_woken) != pdPASS) {
		queue_dropped++;
	}
	portYIELD_FROM_ISR(higher_priority_woken);
}

/* ---- Report ----------------------------------------------------------- */
/* Last report window. Watch it with Live Expressions. Tasks are listed in
   creation order: UI, RFID, STAT, IDLE. */
typedef struct {
	char name[configMAX_TASK_NAME_LEN];
	uint32_t cpu_permille;          /* share of the window, 1000 = 100 % */
	uint32_t stack_free_min_words;  /* stack never used so far (4 bytes each) */
} rtos_task_report_t;

typedef struct {
	uint32_t heap_free_min;         /* bytes */
	uint32_t dropped;               /* events lost because the queue was full */
	trace_summary_t rfid_late;      /* RFID task wake-up - ideal 100 ms grid */
	rtos_task_report_t task[MAX_TASKS];
} rtos_report_t;

rtos_report_t g_sched_report;

static void print_report(void)
{
	static TaskStatus_t tasks[MAX_TASKS];
	static uint32_t previous_runtime[MAX_TASKS + 1U]; /* indexed by xTaskNumber */
	static uint32_t previous_total;
	rtos_report_t *r = &g_sched_report;
	uint32_t total;
	UBaseType_t count = uxTaskGetSystemState(tasks, MAX_TASKS, &total);
	uint32_t window = total - previous_total;

	r->heap_free_min = (uint32_t) xPortGetMinimumEverFreeHeapSize();
	r->dropped = queue_dropped;
	printf("[RTOS] t=%lu ms heap_free_min=%lu dropped=%lu\n",
			(unsigned long) HAL_GetTick(), (unsigned long) r->heap_free_min,
			(unsigned long) r->dropped);
	for (UBaseType_t i = 0; i < count; i++) {
		UBaseType_t id = tasks[i].xTaskNumber; /* 1 = first task created */
		if (id == 0U || id > MAX_TASKS) {
			continue;
		}
		uint32_t used = tasks[i].ulRunTimeCounter - previous_runtime[id];
		previous_runtime[id] = tasks[i].ulRunTimeCounter;

		rtos_task_report_t *t = &r->task[id - 1U];
		strncpy(t->name, tasks[i].pcTaskName, sizeof(t->name) - 1U);
		t->cpu_permille = window ? (uint32_t) (((uint64_t) used * 1000U) / window) : 0U;
		t->stack_free_min_words = tasks[i].usStackHighWaterMark;
		printf("  task %-6s prio=%lu cpu=%lu.%lu%% stack_free_min=%lu words\n",
				t->name, (unsigned long) tasks[i].uxCurrentPriority,
				(unsigned long) (t->cpu_permille / 10U), (unsigned long) (t->cpu_permille % 10U),
				(unsigned long) t->stack_free_min_words);
	}
	previous_total = total;
	trace_stat_take(&stat_rfid_late, &r->rfid_late);
	trace_summary_print("rfid_late", &r->rfid_late);
	app_report();
}

/* ---- Tasks ------------------------------------------------------------ */
static void ui_task(void *argument)
{
	app_event_t event;
	(void) argument;

	app_start(HAL_GetTick());
	app_uart_start_rx();
	for (;;) {
		if (xQueueReceive(event_queue, &event, pdMS_TO_TICKS(APP_TICK_MS)) == pdPASS) {
			app_handle_event(&event, HAL_GetTick());
		}
		app_tick(HAL_GetTick());
	}
}

/* Statistics are only read and cleared here; a value updated by another task
   at the same moment may be lost from one report. That is acceptable for
   measurements and keeps the application free of locks. */
static void stat_task(void *argument)
{
	TickType_t last_wake = xTaskGetTickCount();
	(void) argument;

	for (;;) {
		vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_REPORT_PERIOD_MS));
		print_report();
	}
}

static void rfid_task(void *argument)
{
	app_event_t event;
	TickType_t last_wake = xTaskGetTickCount();
	uint32_t ideal_us;
	(void) argument;

	/* Anchor the ideal 100 ms grid on the first tick-aligned wake-up. */
	vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_RFID_PERIOD_MS));
	ideal_us = trace_now_us() - APP_RFID_PERIOD_MS * 1000U;

	for (;;) {
		vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_RFID_PERIOD_MS));
		ideal_us += APP_RFID_PERIOD_MS * 1000U;
		uint32_t now_us = trace_now_us();
		int32_t late_us = (int32_t) (now_us - ideal_us);
		if (late_us < 0) {
			/* The anchor wake-up was itself late: move the grid to this
			   earlier wake-up so lateness is never negative. */
			ideal_us = now_us;
			late_us = 0;
		}
		trace_stat_add_value(&stat_rfid_late, (uint32_t) late_us);
		if (late_us >= (int32_t) (APP_RFID_PERIOD_MS * 1000U)) {
			ideal_us = now_us; /* fell a whole period behind: restart the grid */
		}

		if (app_rfid_poll(&event)) {
			(void) xQueueSend(event_queue, &event, portMAX_DELAY);
		}
	}
}

void sched_run(void)
{
	event_queue = xQueueCreate(QUEUE_LENGTH, sizeof(app_event_t));
	configASSERT(event_queue != NULL);

	BaseType_t ok = xTaskCreate(ui_task, "UI", UI_STACK_WORDS, NULL, UI_PRIORITY, NULL);
	ok &= xTaskCreate(rfid_task, "RFID", RFID_STACK_WORDS, NULL, RFID_PRIORITY, NULL);
	ok &= xTaskCreate(stat_task, "STAT", STAT_STACK_WORDS, NULL, STAT_PRIORITY, NULL);
	configASSERT(ok == pdPASS);

	vTaskStartScheduler();
	for (;;) {} /* only reached if the idle task could not be created */
}

/* ---- Hooks ------------------------------------------------------------ */
void vApplicationIdleHook(void)
{
	__WFI();
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
	(void) task;
	(void) name;
	taskDISABLE_INTERRUPTS();
	for (;;) {}
}

void vApplicationMallocFailedHook(void)
{
	taskDISABLE_INTERRUPTS();
	for (;;) {}
}

#endif /* APP_USE_RTOS */
