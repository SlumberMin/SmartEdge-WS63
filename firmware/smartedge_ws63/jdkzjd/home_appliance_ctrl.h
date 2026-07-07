#ifndef JDKZJD_HOME_APPLIANCE_CTRL_H
#define JDKZJD_HOME_APPLIANCE_CTRL_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HOME_APPLIANCE_RELAY_COUNT 4

typedef struct {
    uint8_t relay_mask;
    uint8_t last_local_key;
    uint8_t key_pressed_mask;
} home_appliance_state_t;

typedef void (*home_appliance_local_change_cb_t)(const home_appliance_state_t *state);

errcode_t home_appliance_ctrl_init(void);
errcode_t home_appliance_ctrl_set_relay(uint8_t relay_index, bool on);
errcode_t home_appliance_ctrl_toggle_relay(uint8_t relay_index);
void home_appliance_ctrl_get_state(home_appliance_state_t *state);
void home_appliance_ctrl_register_local_change_cb(home_appliance_local_change_cb_t callback);

#ifdef __cplusplus
}
#endif

#endif
