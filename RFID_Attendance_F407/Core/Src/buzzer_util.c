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
} pattern_t;

static const uint16_t STEPS_BEEP[]       = { 35 };
static const uint16_t STEPS_SERIAL_ERR[] = { 200, 200, 500 };
static const uint16_t STEPS_SERIAL_OK[]  = { 50, 100, 100 };
static const uint16_t STEPS_NOT_FOUND[]  = { 300 };
static const uint16_t STEPS_SAVED[]      = { 50, 100, 50 };

#define PATTERN(a) { (a), (uint8_t)(sizeof(a) / sizeof((a)[0])) }

static const pattern_t PATTERNS[] = {
	[BUZZ_BEEP]       = PATTERN(STEPS_BEEP),
	[BUZZ_SERIAL_ERR] = PATTERN(STEPS_SERIAL_ERR),
	[BUZZ_SERIAL_OK]  = PATTERN(STEPS_SERIAL_OK),
	[BUZZ_NOT_FOUND]  = PATTERN(STEPS_NOT_FOUND),
	[BUZZ_SAVED]      = PATTERN(STEPS_SAVED),
};

static const pattern_t *active;
static uint8_t step;
static uint32_t step_end_ms;

static void buzzer_output(uint8_t on)
{
	HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void buzzer_play(buzzer_pattern_t pattern, uint32_t now_ms)
{
	active = &PATTERNS[pattern];
	step = 0;
	step_end_ms = now_ms + active->steps[0];
	buzzer_output(1);
}

void buzzer_update(uint32_t now_ms)
{
	while (active != NULL && (int32_t)(now_ms - step_end_ms) >= 0) {
		step++;
		if (step >= active->length) {
			active = NULL;
			buzzer_output(0);
		} else {
			step_end_ms += active->steps[step];
			buzzer_output((step % 2U) == 0U);
		}
	}
}
