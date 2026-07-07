#ifndef AUDIO_PWM_H
#define AUDIO_PWM_H

#include <stdbool.h>
#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

errcode_t audio_pwm_init(void);
void audio_pwm_play_test(uint16_t freq_hz, uint16_t duration_ms);
errcode_t audio_pwm_stream_start(void);
errcode_t audio_pwm_stream_write_sample(uint8_t sample);
void audio_pwm_stream_stop(void);
void audio_pwm_stream_get_stats(uint32_t *samples, uint32_t *updates, uint32_t *failures);
void audio_pwm_process(void);
bool audio_pwm_is_ready(void);
bool audio_pwm_is_active(void);
const char *audio_pwm_status_text(void);

#ifdef __cplusplus
}
#endif

#endif
