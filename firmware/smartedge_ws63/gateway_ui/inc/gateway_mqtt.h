#ifndef GATEWAY_MQTT_H
#define GATEWAY_MQTT_H

#include <stdbool.h>
#include <stdint.h>

#include "gateway_config.h"
#include "gateway_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef bool (*gateway_mqtt_command_cb_t)(const char *topic, const char *payload,
    char *result_detail, uint32_t result_detail_len);

void gateway_mqtt_start(void);
void gateway_mqtt_request_reconnect(void);
void gateway_mqtt_wait_ready(uint32_t timeout_ms);
void gateway_mqtt_register_command_callback(gateway_mqtt_command_cb_t callback);
void gateway_mqtt_publish_state(const gateway_ui_state_t *state);
bool gateway_mqtt_is_connected(void);
bool gateway_mqtt_has_runtime_config(void);
void gateway_mqtt_get_active_config(gateway_runtime_config_t *config);

#ifdef __cplusplus
}
#endif

#endif
