#ifndef BLE_GATEWAY_SERVER_H
#define BLE_GATEWAY_SERVER_H

#include <stdbool.h>
#include <stdint.h>

#include "bts_le_gap.h"
#include "errcode.h"
#include "gateway_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ble_gateway_server_rx_callback_t)(const gateway_frame_t *frame);

typedef struct {
    bool ble_ready;
    bool advertising;
    bool raw_connected;
    bool connected;
    uint16_t conn_id;
    uint32_t last_activity_ms;
} ble_gateway_server_state_t;

void ble_gateway_server_register_rx_callback(ble_gateway_server_rx_callback_t cb);
errcode_t ble_gateway_server_register_gatt_callbacks(void);
void ble_gateway_server_on_ble_enabled(errcode_t status);
void ble_gateway_server_on_conn_state_change(uint16_t conn_id, bd_addr_t *addr,
    gap_ble_conn_state_t conn_state, gap_ble_pair_state_t pair_state, gap_ble_disc_reason_t disc_reason);
void ble_gateway_server_on_mtu_changed(uint8_t server_id, uint16_t conn_id, uint16_t mtu_size, errcode_t status);
errcode_t ble_gateway_server_notify_frame(const gateway_frame_t *frame);
void ble_gateway_server_get_state(ble_gateway_server_state_t *state);
bool ble_gateway_server_is_connected(void);

#ifdef __cplusplus
}
#endif

#endif
