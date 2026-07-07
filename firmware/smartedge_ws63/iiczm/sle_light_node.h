#ifndef SLE_LIGHT_NODE_H
#define SLE_LIGHT_NODE_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"
#include "gateway_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t brightness_percent;
    uint8_t cct_percent;
    uint8_t relay_state;
    uint8_t rgb_on;
    uint8_t rgb_brightness;
    uint8_t rgb_r;
    uint8_t rgb_g;
    uint8_t rgb_b;
    uint8_t rgb_effect;
} light_node_state_packet_t;

typedef void (*sle_light_node_rx_callback_t)(const gateway_frame_t *frame);

errcode_t sle_light_node_init(uint8_t node_addr, const char *adv_name);
void sle_light_node_register_rx_callback(sle_light_node_rx_callback_t callback);
bool sle_light_node_is_connected(void);
errcode_t sle_light_node_send_register(void);
errcode_t sle_light_node_send_heartbeat(uint8_t battery_percent);
errcode_t sle_light_node_send_state(const light_node_state_packet_t *packet);
errcode_t sle_light_node_send_ack(uint8_t ack_cmd, uint8_t result);

#ifdef __cplusplus
}
#endif

#endif
