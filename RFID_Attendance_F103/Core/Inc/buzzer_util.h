/*
 * buzzer_util.h - non-blocking buzzer patterns.
 *
 * buzzer_play() starts a pattern and returns at once; buzzer_update() must be
 * called periodically (every APP_TICK_MS) to switch the buzzer on and off.
 * Triple alerts finish before the newest pending notification is played.
 * Pending notifications are separated by a 180 ms silent gap.
 */

#ifndef INC_BUZZER_UTIL_H_
#define INC_BUZZER_UTIL_H_

#include <stdint.h>

/* All tones: 3 kHz, 180 ms on; triple alerts have 180 ms gaps. */
#define BUZZ_SHORT_MS 180U
#define BUZZ_SINGLE_SUCCESS 1
#define BUZZ_PRESERVE_LATE_STEPS 1

typedef enum {
    BUZZ_BEEP,
    BUZZ_SERIAL_ERR,
    BUZZ_SERIAL_OK,
    BUZZ_NOT_FOUND,
    BUZZ_SAVED,
    BUZZ_BUTTON,
    BUZZ_DUPLICATE
} buzzer_pattern_t;

void buzzer_play(buzzer_pattern_t pattern, uint32_t now_ms);
void buzzer_update(uint32_t now_ms);
/* F103 board adapter: configure and gate the TIM1_CH1 carrier on PA8. */
void board_buzzer_write(uint8_t on);
void board_buzzer_frequency(uint16_t hz);

#endif /* INC_BUZZER_UTIL_H_ */
