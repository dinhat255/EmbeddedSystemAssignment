/*
 * app_config.h - build-time choices shared by the application and FreeRTOS.
 */

#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/*
 * Scheduler selection:
 *   1 = FreeRTOS: UI task + RFID task, ISRs post events to a queue (sched_rtos.c)
 *   0 = periodic round-robin super loop with interrupts (sched_superloop.c)
 * The application logic in app.c is the same for both.
 */
#ifndef APP_USE_RTOS
#define APP_USE_RTOS 0
#endif

#define APP_BUTTON_COOLDOWN_MS 500U /* minimum time between accepted mode changes */

#define APP_TICK_MS          10U   /* timeouts, buzzer and LED timing */
#define APP_RFID_PERIOD_MS   100U  /* card polling period */
#define APP_REPORT_PERIOD_MS 5000U /* SWV/ITM statistics period */

/*
 * NVIC priorities, priority group 4 (4 preemption bits, 0 = highest).
 * ISRs that call FreeRTOS "FromISR" functions must use a number >= 5
 * (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY).
 */
#define APP_IRQ_PRIO_UART    6U
#define APP_IRQ_PRIO_BUTTON  7U

#endif /* APP_CONFIG_H */
