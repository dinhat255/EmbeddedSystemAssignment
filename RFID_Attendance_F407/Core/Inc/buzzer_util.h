/*
 * buzzer_util.h - non-blocking buzzer patterns.
 *
 * buzzer_play() starts a pattern and returns at once; buzzer_update() must be
 * called periodically (every APP_TICK_MS) to switch the buzzer on and off.
 * A new pattern replaces the one that is playing.
 */

#ifndef INC_BUZZER_UTIL_H_
#define INC_BUZZER_UTIL_H_

#include <stdint.h>

typedef enum {
	BUZZ_BEEP,       /* 35 ms                       */
	BUZZ_SERIAL_ERR, /* 200 on, 200 off, 500 on     */
	BUZZ_SERIAL_OK,  /* 50 on, 100 off, 100 on      */
	BUZZ_NOT_FOUND,  /* 300 ms                      */
	BUZZ_SAVED       /* 50 on, 100 off, 50 on       */
} buzzer_pattern_t;

void buzzer_play(buzzer_pattern_t pattern, uint32_t now_ms);
void buzzer_update(uint32_t now_ms);

#endif /* INC_BUZZER_UTIL_H_ */
