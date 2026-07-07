#ifndef GATEWAY_FRAME_H
#define GATEWAY_FRAME_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GATEWAY_FRAME_HEAD              0xAA
#define GATEWAY_FRAME_MIN_LEN           6
#define GATEWAY_FRAME_MAX_PAYLOAD_LEN   247
#define GATEWAY_FRAME_MAX_LEN           (GATEWAY_FRAME_MIN_LEN + GATEWAY_FRAME_MAX_PAYLOAD_LEN)

#define GATEWAY_ADDR_GATEWAY            0x00
#define GATEWAY_ADDR_BROADCAST          0xFF
#define GATEWAY_ADDR_NODE_MIN           0x01
#define GATEWAY_ADDR_NODE_MAX           0x0F
#define GATEWAY_ADDR_GROUP_MIN          0x10
#define GATEWAY_ADDR_GROUP_MAX          0x1F
#define GATEWAY_ADDR_GROUP_LIGHTING     0x10
#define GATEWAY_ADDR_GROUP_ENVIRONMENT  0x11
#define GATEWAY_ADDR_GROUP_APPLIANCE    0x12
#define GATEWAY_ADDR_GROUP_SECURITY     0x13

#define GATEWAY_SLE_SERVICE_UUID        0xFF00
#define GATEWAY_SLE_CTRL_UUID           0xFF01
#define GATEWAY_SLE_STATUS_UUID         0xFF02
#define GATEWAY_SLE_SYNC_UUID           0xFF03

typedef enum {
    GATEWAY_CMD_LIGHT_ON = 0x01,
    GATEWAY_CMD_LIGHT_OFF = 0x02,
    GATEWAY_CMD_LIGHT_BRIGHTNESS = 0x03,
    GATEWAY_CMD_LIGHT_CCT = 0x04,
    GATEWAY_CMD_RELAY_CTRL = 0x05,
    GATEWAY_CMD_IR_SEND = 0x06,
    GATEWAY_CMD_SECURITY_ARM = 0x07,
    GATEWAY_CMD_SCENE_EXEC = 0x08,
    GATEWAY_CMD_SENSOR_READ = 0x09,
    GATEWAY_CMD_WS2812_CTRL = 0x0A,        /* [on, brightness, r, g, b, effect] */

    GATEWAY_CMD_TEMP_HUM_REPORT = 0x40,
    GATEWAY_CMD_LIGHT_STATE_REPORT = 0x43,
    GATEWAY_CMD_RELAY_STATE_REPORT = 0x44,
    GATEWAY_CMD_SECURITY_STATE_REPORT = 0x45,
    GATEWAY_CMD_SENSOR_READ_REPLY = 0x46,   /* [T×2, H×2, L×2, reserved×4] 10B */
    GATEWAY_CMD_PM25_REPORT = 0x47,         /* [PM2.5_lo, PM2.5_hi, reserved×2] 4B */
    GATEWAY_CMD_UV_REPORT = 0x48,           /* [uv_index, voltage_mv_hi, voltage_mv_lo] 3B */
    GATEWAY_CMD_PRESSURE_REPORT = 0x49,     /* [P0, P1, P2, P3] 4B int32 大端 Pa */

    GATEWAY_CMD_SYNC_SCENE = 0x80,
    GATEWAY_CMD_SYNC_LIGHT_GROUP = 0x81,
    GATEWAY_CMD_SYNC_ALARM = 0x82,

    GATEWAY_CMD_HEARTBEAT_QUERY = 0xC0,
    GATEWAY_CMD_HEARTBEAT_ACK = 0xC1,
    GATEWAY_CMD_NODE_REGISTER = 0xC2,
    GATEWAY_CMD_REGISTER_ACK = 0xC3,
    GATEWAY_CMD_COMMON_ACK = 0xC4,
    GATEWAY_CMD_NODE_OFFLINE = 0xC5,
    GATEWAY_CMD_ALARM_REPORT = 0xE0,
    GATEWAY_CMD_PARAM_CONFIG = 0xF0,
    GATEWAY_CMD_PARAM_CONFIG_ACK = 0xF1,
    GATEWAY_CMD_GATEWAY_CONFIG = 0xF2,
    GATEWAY_CMD_GATEWAY_CONFIG_ACK = 0xF3,
    GATEWAY_CMD_GATEWAY_STATUS_QUERY = 0xF4,
    GATEWAY_CMD_GATEWAY_STATUS_REPLY = 0xF5,
} gateway_cmd_t;

typedef enum {
    GATEWAY_FRAME_OK = 0,
    GATEWAY_FRAME_ERR_ARG = -1,
    GATEWAY_FRAME_ERR_LENGTH = -2,
    GATEWAY_FRAME_ERR_HEAD = -3,
    GATEWAY_FRAME_ERR_CHECKSUM = -4,
} gateway_frame_status_t;

typedef struct {
    uint8_t src_addr;
    uint8_t dst_addr;
    uint8_t cmd;
    uint8_t payload_len;
    uint8_t payload[GATEWAY_FRAME_MAX_PAYLOAD_LEN];
} gateway_frame_t;

uint8_t gateway_frame_checksum(const uint8_t *data, uint16_t len);
int gateway_frame_encode(const gateway_frame_t *frame, uint8_t *out_buf, uint16_t out_buf_size, uint16_t *out_len);
int gateway_frame_decode(const uint8_t *buf, uint16_t buf_len, gateway_frame_t *out_frame);
bool gateway_frame_is_for_local(const gateway_frame_t *frame, uint8_t local_addr);

#ifdef __cplusplus
}
#endif

#endif
