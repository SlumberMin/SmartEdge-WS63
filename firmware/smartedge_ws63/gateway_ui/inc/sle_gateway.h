#ifndef SLE_GATEWAY_H
#define SLE_GATEWAY_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"
#include "gateway_frame.h"
#include "sle_common.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SLE_GATEWAY_MAX_NODES           8
#define SLE_GATEWAY_MAX_FRAME_LEN       GATEWAY_FRAME_MAX_LEN

typedef enum {
    SLE_GATEWAY_STATE_IDLE = 0,
    SLE_GATEWAY_STATE_INITING,
    SLE_GATEWAY_STATE_SCANNING,
    SLE_GATEWAY_STATE_CONNECTING,
    SLE_GATEWAY_STATE_CONNECTED,
} sle_gateway_state_t;

typedef enum {
    SLE_GATEWAY_EVENT_READY = 0,
    SLE_GATEWAY_EVENT_SCAN_STARTED,
    SLE_GATEWAY_EVENT_SCAN_STOPPED,
    SLE_GATEWAY_EVENT_NODE_FOUND,
    SLE_GATEWAY_EVENT_NODE_CONNECTED,
    SLE_GATEWAY_EVENT_NODE_DISCONNECTED,
    SLE_GATEWAY_EVENT_FRAME_RX,
    SLE_GATEWAY_EVENT_FRAME_TX,
    SLE_GATEWAY_EVENT_ERROR,
} sle_gateway_event_t;

typedef struct {
    bool in_use;
    bool connected;
    bool paired;
    uint8_t node_addr;
    uint8_t battery_percent;
    uint16_t conn_id;
    uint16_t value_handle;
    uint16_t notify_handle;
    sle_addr_t sle_addr;
} sle_gateway_node_info_t;

typedef struct {
    sle_gateway_event_t event;
    uint16_t conn_id;
    uint8_t node_addr;
    errcode_t status;
} sle_gateway_event_info_t;

typedef void (*sle_gateway_rx_callback_t)(const gateway_frame_t *frame, uint16_t conn_id);
typedef void (*sle_gateway_event_callback_t)(const sle_gateway_event_info_t *info);

errcode_t sle_gateway_init(void);
void sle_gateway_process(void);
errcode_t sle_gateway_start_scan(void);
errcode_t sle_gateway_send_frame(uint8_t dst_addr, uint8_t cmd, const uint8_t *payload, uint8_t payload_len);
errcode_t sle_gateway_send_frame_ex(const gateway_frame_t *frame);
errcode_t sle_gateway_broadcast_frame(uint8_t cmd, const uint8_t *payload, uint8_t payload_len);
void sle_gateway_register_rx_callback(sle_gateway_rx_callback_t callback);
void sle_gateway_register_event_callback(sle_gateway_event_callback_t callback);
uint8_t sle_gateway_get_node_count(void);
bool sle_gateway_get_node_info(uint8_t index, sle_gateway_node_info_t *info);
sle_gateway_state_t sle_gateway_get_state(void);
const char *sle_gateway_get_state_text(void);

#ifdef __cplusplus
}
#endif

#endif
