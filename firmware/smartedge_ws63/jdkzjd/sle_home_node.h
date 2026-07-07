#ifndef JDKZJD_SLE_HOME_NODE_H
#define JDKZJD_SLE_HOME_NODE_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"
#include "gateway_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t relay_mask;
    uint8_t last_local_key;
    uint8_t ir_code_len;
    uint8_t ir_slot_mask;
} home_node_state_packet_t;

typedef void (*sle_home_node_rx_callback_t)(const gateway_frame_t *frame);

errcode_t sle_home_node_init(uint8_t node_addr, const char *adv_name);
void sle_home_node_register_rx_callback(sle_home_node_rx_callback_t callback);
bool sle_home_node_is_connected(void);
errcode_t sle_home_node_send_register(void);
errcode_t sle_home_node_send_heartbeat(uint8_t battery_percent);
errcode_t sle_home_node_send_state(const home_node_state_packet_t *packet);
errcode_t sle_home_node_send_ack(uint8_t ack_cmd, uint8_t result);

#ifdef __cplusplus
}
#endif

#endif
