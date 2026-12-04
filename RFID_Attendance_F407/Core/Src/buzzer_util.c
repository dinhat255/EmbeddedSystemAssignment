/*
 * buzzer_util.c - non-blocking buzzer patterns.
 *
 * A pattern is a list of durations in ms. Even steps are "on", odd steps are
 * "off"; the buzzer is switched off after the last step.
 */

#include "defines.h"
#include "main.h"
#include "buzzer_util.h"

typedef struct {
	const uint16_t *steps;
	uint8_t length;
	uint16_t frequency_hz;
} pattern_t;

static const uint16_t STEPS_SINGLE[] = { 180 };
static const uint16_t STEPS_LONG[] = { BUZZ_LONG_MS };
static const uint16_t STEPS_TRIPLE[] = { 180, 180, 180, 180, 180 };
#define PATTERN(a) { (a), (uint8_t)(sizeof(a) / sizeof((a)[0])), 3000 } /* Hz, ignored by an active buzzer */
static const pattern_t PATTERNS[] = {
    [BUZZ_BEEP] = PATTERN(STEPS_LONG),
    [BUZZ_BUTTON] = PATTERN(STEPS_SINGLE),
    [BUZZ_SAVED] = PATTERN(STEPS_SINGLE),
    [BUZZ_SERIAL_OK] = PATTERN(STEPS_SINGLE),
    [BUZZ_SERIAL_ERR] = PATTERN(STEPS_TRIPLE),
    [BUZZ_NOT_FOUND] = PATTERN(STEPS_TRIPLE),
    [BUZZ_DUPLICATE] = PATTERN(STEPS_TRIPLE),
};

static const pattern_t *active;
static const pattern_t *pending;
static uint8_t step;
static uint32_t step_end_ms;

static void buzzer_output(uint8_t on)
{
	board_buzzer_write(on);
}

void buzzer_play(buzzer_pattern_t pattern, uint32_t now_ms)
{
	/* Finish an alert before playing another event. Retain the newest
	 * pending notification without building an unbounded sound backlog. */
	if ((active != NULL && active->length > 1U) || pending != NULL) {
		pending = &PATTERNS[pattern];
		return;
	}
	board_buzzer_write(0);
	active = &PATTERNS[pattern];
	board_buzzer_frequency(active->frequency_hz);
	step = 0;
	step_end_ms = now_ms + active->steps[0];
	buzzer_output(1);
}

void buzzer_update(uint32_t now_ms)
{
	if (active == NULL && pending != NULL &&
			(int32_t)(now_ms - step_end_ms) >= 0) {
		active = pending;
		pending = NULL;
		board_buzzer_frequency(active->frequency_hz);
		step = 0;
		step_end_ms = now_ms + active->steps[0];
		buzzer_output(1);
		return;
	}
	/* A late poll must not collapse the gap and next tone into one call.
	 * Start each new step from when the output actually changes. */
	if (active != NULL && (int32_t)(now_ms - step_end_ms) >= 0) {
		step++;
		if (step >= active->length) {
			active = NULL;
			buzzer_output(0);
			step_end_ms = now_ms + 180U; /* separate consecutive notifications */
		} else {
			step_end_ms = now_ms + active->steps[step];
			buzzer_output((step % 2U) == 0U);
		}
	}
}
