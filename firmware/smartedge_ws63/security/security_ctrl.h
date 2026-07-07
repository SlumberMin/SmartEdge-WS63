#ifndef SMARTEDGE_SECURITY_CTRL_H
#define SMARTEDGE_SECURITY_CTRL_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool door_open;
    bool water_alarm;
    bool smoke_alarm;
    bool button_alarm;
    bool armed;
    bool remote_alarm;
    bool alarm_active;
    uint8_t alarm_type;
    uint8_t alarm_level;
} security_state_t;

errcode_t security_ctrl_init(void);
bool security_ctrl_poll(security_state_t *out_state);
void security_ctrl_get_state(security_state_t *out_state);
void security_ctrl_set_armed(bool armed);
void security_ctrl_set_remote_alarm(bool enabled);
void security_ctrl_clear_button_alarm(void);
void security_ctrl_update_buzzer(void);

#ifdef __cplusplus
}
#endif

#endif
