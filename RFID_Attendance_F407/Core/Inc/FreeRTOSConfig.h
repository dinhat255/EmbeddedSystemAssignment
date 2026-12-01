/*
 * FreeRTOSConfig.h - FreeRTOS kernel configuration for the STM32F407.
 *
 * The kernel sources are always compiled; with APP_USE_RTOS = 0 nothing
 * references them and the linker drops them (--gc-sections).
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include <stdint.h>
#include "app_config.h"

extern uint32_t SystemCoreClock;
extern uint32_t trace_now_us(void);

/* Scheduler */
#define configUSE_PREEMPTION                    1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 1
#define configUSE_TIME_SLICING                  1
#define configCPU_CLOCK_HZ                      (SystemCoreClock)
#define configTICK_RATE_HZ                      1000
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_32_BITS
#define configMAX_PRIORITIES                    4
#define configMINIMAL_STACK_SIZE                128
#define configMAX_TASK_NAME_LEN                 8
#define configIDLE_SHOULD_YIELD                 1

/* Memory: heap_4, dynamic allocation only */
#define configSUPPORT_DYNAMIC_ALLOCATION        1
#define configSUPPORT_STATIC_ALLOCATION         0
#define configTOTAL_HEAP_SIZE                   (12U * 1024U)

/* Features used by this application */
#define configUSE_MUTEXES                       0
#define configUSE_TIMERS                        0
#define configUSE_TASK_NOTIFICATIONS            1
#define configUSE_IDLE_HOOK                     1 /* WFI while idle */
#define configUSE_TICK_HOOK                     0
#define configUSE_MALLOC_FAILED_HOOK            1
#define configCHECK_FOR_STACK_OVERFLOW          2

/* Run-time statistics: TIM2 microsecond counter (see trace.c) */
#define configUSE_TRACE_FACILITY                1
#define configGENERATE_RUN_TIME_STATS           1
#define configRUN_TIME_COUNTER_TYPE             uint32_t
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() /* started by trace_init() */
#define portGET_RUN_TIME_COUNTER_VALUE()        trace_now_us()

/* API functions to include */
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskDelayUntil                 1
#define INCLUDE_uxTaskGetStackHighWaterMark     1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_vTaskSuspend                    0
#define INCLUDE_vTaskDelete                     0

/* Cortex-M4 interrupt priorities: 4 priority bits, 15 = lowest. */
#define configPRIO_BITS                              4
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY      15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY \
	(configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
	(configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

#define configASSERT(x) \
	if ((x) == 0) { taskDISABLE_INTERRUPTS(); for (;;) {} }

/* The port provides the SVC and PendSV handlers. SysTick_Handler in
   stm32f4xx_it.c drives both the HAL tick and the kernel tick. */
#if APP_USE_RTOS
#define vPortSVCHandler    SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#endif

#endif /* FREERTOS_CONFIG_H */
