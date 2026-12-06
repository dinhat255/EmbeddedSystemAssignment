/*
 * trace.h - microsecond timestamps and simple latency statistics.
 *
 * DWT cycle deltas are accumulated into 32-bit microsecond timestamps.
 * Call at least once per DWT wrap; unsigned timestamp subtraction handles
 * the microsecond counter wrapping after about 71 minutes.
 *
 * Every report period the statistics are summarized into global report
 * structures (g_app_report, g_sched_report) that can be watched with
 * STM32CubeIDE Live Expressions over SWD, and also printed with printf()
 * (SWV/ITM port 0, only visible when PB3/SWO is not used by SPI1).
 */

#ifndef TRACE_H
#define TRACE_H

#include <stdint.h>

typedef struct {
	uint32_t count;
	uint32_t last_us;
	uint32_t max_us;
	uint64_t sum_us;
} trace_stat_t;

/* One report window of a statistic, in microseconds. */
typedef struct {
	uint32_t n;
	uint32_t last_us;
	uint32_t avg_us;
	uint32_t max_us;
} trace_summary_t;

void trace_init(void);
uint32_t trace_now_us(void);

/* Record the time elapsed since start_us. */
void trace_stat_add(trace_stat_t *stat, uint32_t start_us);
/* Record a value that is already a duration in microseconds. */
void trace_stat_add_value(trace_stat_t *stat, uint32_t value_us);
/* Copy the statistic into *out, then clear it for the next window. */
void trace_stat_take(trace_stat_t *stat, trace_summary_t *out);
/* Print "name n=.. last=.. avg=.. max=.." */
void trace_summary_print(const char *name, const trace_summary_t *summary);

#endif /* TRACE_H */
