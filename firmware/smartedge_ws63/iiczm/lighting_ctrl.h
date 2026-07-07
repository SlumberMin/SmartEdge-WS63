#ifndef LIGHTING_CTRL_H
#define LIGHTING_CTRL_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool power_on;
    uint8_t brightness_percent;
    uint8_t cct_percent;
    uint8_t cold_duty;
    uint8_t warm_duty;
    bool relay_on;
} lighting_ctrl_state_t;

errcode_t lighting_ctrl_init(void);
errcode_t lighting_ctrl_set_power(bool on);
errcode_t lighting_ctrl_set_brightness(uint8_t brightness_percent);
errcode_t lighting_ctrl_set_cct(uint8_t cct_percent);
errcode_t lighting_ctrl_set_brightness_cct(uint8_t brightness_percent, uint8_t cct_percent);
void lighting_ctrl_display_tick(uint32_t elapsed_ms);
void lighting_ctrl_get_state(lighting_ctrl_state_t *state);

#ifdef __cplusplus
}
#endif

#endif
