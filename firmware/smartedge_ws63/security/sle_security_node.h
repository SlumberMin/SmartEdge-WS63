#ifndef SMARTEDGE_SLE_SECURITY_NODE_H
#define SMARTEDGE_SLE_SECURITY_NODE_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"
#include "gateway_frame.h"
#include "security_ctrl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*sle_security_node_rx_callback_t)(const gateway_frame_t *frame);

errcode_t sle_security_node_init(uint8_t node_addr, const char *adv_name);
void sle_security_node_register_rx_callback(sle_security_node_rx_callback_t callback);
bool sle_security_node_is_connected(void);
errcode_t sle_security_node_send_register(void);
errcode_t sle_security_node_send_heartbeat(uint8_t battery_percent);
errcode_t sle_security_node_send_state(const security_state_t *state);
errcode_t sle_security_node_send_alarm(uint8_t alarm_type, uint8_t alarm_level);
errcode_t sle_security_node_send_ack(uint8_t ack_cmd, uint8_t result);

#ifdef __cplusplus
}
#endif

#endif
