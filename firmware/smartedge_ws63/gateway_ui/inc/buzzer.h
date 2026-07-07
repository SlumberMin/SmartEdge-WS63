#ifndef BUZZER_H
#define BUZZER_H

#include <stdbool.h>
#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef CONFIG_BUZZER_PIN
#define BUZZER_PIN CONFIG_BUZZER_PIN
#else
#define BUZZER_PIN 0  /* GPIO_00: active buzzer */
#endif

typedef enum {
    BUZZER_STATE_IDLE = 0,
    BUZZER_STATE_PLAYING
} buzzer_state_t;

errcode_t buzzer_init(void);
errcode_t buzzer_deinit(void);
void buzzer_beep(uint16_t freq_hz, uint16_t duration_ms);
void buzzer_play_lanhuacao(void);
void buzzer_process(void);
void buzzer_stop(void);
uint8_t buzzer_cycle_pin_mode(void);
uint8_t buzzer_get_pin_mode(void);
buzzer_state_t buzzer_get_state(void);
bool buzzer_is_busy(void);

#ifdef __cplusplus
}
#endif

#endif
