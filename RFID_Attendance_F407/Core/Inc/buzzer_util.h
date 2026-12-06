/*
 * buzzer_util.h - non-blocking buzzer patterns.
 *
 * buzzer_play() starts a pattern and returns at once; buzzer_update() must be
 * called periodically (every APP_TICK_MS) to switch the buzzer on and off.
 * Triple alerts finish before the newest pending notification is played.
 * Pending notifications are separated by a 180 ms silent gap.
 *
 * Feedback rule: one 180 ms tone = success, three 180 ms tones = problem.
 * A registered card (attendance logged) gets one long 600 ms tone so it is
 * easy to tell apart from a button press or a saved UID.
 */

#ifndef INC_BUZZER_UTIL_H_
#define INC_BUZZER_UTIL_H_

#include <stdint.h>

/* All tones: 180 ms on; triple alerts have 180 ms gaps. */
#define BUZZ_SHORT_MS 180U
#define BUZZ_LONG_MS 600U
#define BUZZ_LONG_SUCCESS 1
#define BUZZ_SINGLE_SUCCESS 1
#define BUZZ_PRESERVE_LATE_STEPS 1

typedef enum {
	BUZZ_BEEP,       /* user found (R|name-id)          : 1 long tone */
	BUZZ_SERIAL_ERR, /* link lost, save failed (S|ERR)  : 3 tones */
	BUZZ_SERIAL_OK,  /* server heartbeat received       : 1 tone  */
	BUZZ_NOT_FOUND,  /* unknown card (R|ERR)            : 3 tones */
	BUZZ_SAVED,      /* UID saved (S|OK)                : 1 tone  */
	BUZZ_BUTTON,     /* READ/SAVE mode changed          : 1 tone  */
	BUZZ_DUPLICATE   /* UID already saved (S|DUP)       : 3 tones */
} buzzer_pattern_t;

void buzzer_play(buzzer_pattern_t pattern, uint32_t now_ms);
void buzzer_update(uint32_t now_ms);
/* Board adapter (main.c). F407: active buzzer on PD6, so the pitch is fixed
 * by the buzzer and board_buzzer_frequency() does nothing. */
void board_buzzer_write(uint8_t on);
void board_buzzer_frequency(uint16_t hz);

#endif /* INC_BUZZER_UTIL_H_ */
