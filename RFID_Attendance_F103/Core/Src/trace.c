/*
 * trace.c - microsecond timestamps (DWT) and latency statistics.
 */

#include <stdio.h>
#include "main.h"
#include "trace.h"

static uint32_t previous_cycles, elapsed_us, remainder_cycles;
static uint32_t cycles_per_us;
void trace_init(void) {
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  cycles_per_us = HAL_RCC_GetHCLKFreq() / 1000000U;
  previous_cycles = DWT->CYCCNT;
  elapsed_us = remainder_cycles = 0;
}
uint32_t trace_now_us(void) {
  uint32_t mask = __get_PRIMASK();
  __disable_irq();
  uint32_t now = DWT->CYCCNT;
  uint32_t delta = now - previous_cycles;
  previous_cycles = now;
  elapsed_us += delta / cycles_per_us;
  remainder_cycles += delta % cycles_per_us;
  elapsed_us += remainder_cycles / cycles_per_us;
  remainder_cycles %= cycles_per_us;
  uint32_t result = elapsed_us;
  __set_PRIMASK(mask);
  return result;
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
