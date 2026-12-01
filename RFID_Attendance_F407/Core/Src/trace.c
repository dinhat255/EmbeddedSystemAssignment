/*
 * trace.c - microsecond timestamps (TIM2) and latency statistics.
 */

#include <stdio.h>
#include "main.h"
#include "trace.h"

void trace_init(void)
{
	/* TIM2 sits on APB1. Its kernel clock is 2 x PCLK1 when APB1 is divided. */
	uint32_t timer_clock = HAL_RCC_GetPCLK1Freq();
	if ((RCC->CFGR & RCC_CFGR_PPRE1) != RCC_CFGR_PPRE1_DIV1) {
		timer_clock *= 2U;
	}

	__HAL_RCC_TIM2_CLK_ENABLE();
	TIM2->CR1 = 0;
	TIM2->PSC = (timer_clock / 1000000U) - 1U;
	TIM2->ARR = 0xFFFFFFFFU;
	TIM2->EGR = TIM_EGR_UG; /* load the prescaler now */
	TIM2->CNT = 0;
	TIM2->CR1 = TIM_CR1_CEN;

#ifdef DEBUG
	/* Keep the debug clock running while the core sleeps in WFI, so the
	   debugger and Live Expressions stay connected. */
	DBGMCU->CR |= DBGMCU_CR_DBG_SLEEP;
#endif
}

uint32_t trace_now_us(void)
{
	return TIM2->CNT;
}

void trace_stat_add_value(trace_stat_t *stat, uint32_t value_us)
{
	stat->count++;
	stat->last_us = value_us;
	stat->sum_us += value_us;
	if (value_us > stat->max_us) {
		stat->max_us = value_us;
	}
}

void trace_stat_add(trace_stat_t *stat, uint32_t start_us)
{
	trace_stat_add_value(stat, trace_now_us() - start_us);
}

void trace_stat_take(trace_stat_t *stat, trace_summary_t *out)
{
	out->n = stat->count;
	out->last_us = stat->last_us;
	out->avg_us = stat->count ? (uint32_t)(stat->sum_us / stat->count) : 0U;
	out->max_us = stat->max_us;
	stat->count = 0;
	stat->sum_us = 0;
	stat->max_us = 0;
}

void trace_summary_print(const char *name, const trace_summary_t *summary)
{
	printf("  %-12s n=%lu last=%lu avg=%lu max=%lu us\n", name,
			(unsigned long)summary->n, (unsigned long)summary->last_us,
			(unsigned long)summary->avg_us, (unsigned long)summary->max_us);
}
