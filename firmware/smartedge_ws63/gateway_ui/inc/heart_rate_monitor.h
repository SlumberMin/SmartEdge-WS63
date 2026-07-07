#ifndef HEART_RATE_MONITOR_H
#define HEART_RATE_MONITOR_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool ble_ready;
    bool scanning;
    bool has_measurement;
    bool ble_gateway_connected;
    uint8_t heart_rate_bpm;
    int8_t rssi;
    char device_name[32];
} heart_rate_monitor_state_t;

errcode_t heart_rate_monitor_init(void);
void heart_rate_monitor_set_active(bool active);
void heart_rate_monitor_process(void);
void heart_rate_monitor_get_state(heart_rate_monitor_state_t *state);

#ifdef __cplusplus
}
#endif

#endif
