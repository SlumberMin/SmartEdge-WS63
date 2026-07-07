#ifndef GATEWAY_RADAR_PRESENCE_H
#define GATEWAY_RADAR_PRESENCE_H

#include <stdbool.h>
#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool ready;
    bool present;
    uint8_t target_count;
    int16_t nearest_cm;
    int16_t nearest_velocity_cms;
    uint32_t update_count;
} gateway_radar_presence_state_t;

errcode_t gateway_radar_presence_init(void);
bool gateway_radar_presence_is_ready(void);
void gateway_radar_presence_get_state(gateway_radar_presence_state_t *state);
bool gateway_radar_presence_consume_changed(bool *present);

#ifdef __cplusplus
}
#endif

#endif
