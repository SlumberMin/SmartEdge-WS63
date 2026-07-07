#ifndef GATEWAY_CONFIG_H
#define GATEWAY_CONFIG_H

#include <stdbool.h>
#include <stdint.h>
#include "errcode.h"
#include "gateway_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GATEWAY_CONFIG_SSID_MAX       33
#define GATEWAY_CONFIG_PSK_MAX        65
#define GATEWAY_CONFIG_URI_MAX        160
#define GATEWAY_CONFIG_ID_MAX         96
#define GATEWAY_CONFIG_USER_MAX       96
#define GATEWAY_CONFIG_PASSWORD_MAX   128
#define GATEWAY_CONFIG_TOPIC_MAX      160

#define GATEWAY_CONFIG_TLV_WIFI_SSID      0x01
#define GATEWAY_CONFIG_TLV_WIFI_PSK       0x02
#define GATEWAY_CONFIG_TLV_MQTT_BROKER    0x03
#define GATEWAY_CONFIG_TLV_MQTT_CLIENT_ID 0x04
#define GATEWAY_CONFIG_TLV_MQTT_USERNAME  0x05
#define GATEWAY_CONFIG_TLV_MQTT_PASSWORD  0x06
#define GATEWAY_CONFIG_TLV_REPORT_TOPIC   0x07
#define GATEWAY_CONFIG_TLV_COMMAND_TOPIC  0x08
#define GATEWAY_CONFIG_TLV_QOS            0x09
#define GATEWAY_CONFIG_TLV_WIFI_IP        0x0A

#define GATEWAY_CONFIG_ACK_OK             0x00
#define GATEWAY_CONFIG_ACK_BAD_ARG        0x01
#define GATEWAY_CONFIG_ACK_BAD_SEQ        0x02
#define GATEWAY_CONFIG_ACK_TOO_LARGE      0x03
#define GATEWAY_CONFIG_ACK_PARSE_FAIL     0x04
#define GATEWAY_CONFIG_ACK_SAVE_FAIL      0x05

typedef struct {
    bool valid;
    uint32_t revision;
    uint8_t qos;
    char wifi_ssid[GATEWAY_CONFIG_SSID_MAX];
    char wifi_psk[GATEWAY_CONFIG_PSK_MAX];
    char mqtt_broker[GATEWAY_CONFIG_URI_MAX];
    char mqtt_client_id[GATEWAY_CONFIG_ID_MAX];
    char mqtt_username[GATEWAY_CONFIG_USER_MAX];
    char mqtt_password[GATEWAY_CONFIG_PASSWORD_MAX];
    char mqtt_report_topic[GATEWAY_CONFIG_TOPIC_MAX];
    char mqtt_command_topic[GATEWAY_CONFIG_TOPIC_MAX];
} gateway_runtime_config_t;

void gateway_config_init(void);
bool gateway_config_get(gateway_runtime_config_t *out_config);
bool gateway_config_is_valid(void);
bool gateway_config_has_wifi(void);
bool gateway_config_has_mqtt(void);
uint32_t gateway_config_revision(void);
errcode_t gateway_config_save(const gateway_runtime_config_t *config);
uint8_t gateway_config_handle_fragment(const uint8_t *payload, uint8_t payload_len, bool *applied);
uint8_t gateway_config_build_status_payload(uint8_t *payload, uint8_t payload_size,
    bool wifi_online, bool mqtt_online, bool ble_connected, bool gesture_auto_enabled);
uint8_t gateway_config_build_status_payload_ex(uint8_t *payload, uint8_t payload_size,
    bool wifi_online, bool mqtt_online, bool ble_connected, bool gesture_auto_enabled,
    bool sd_ready, uint8_t heart_rate_bpm, int8_t heart_rate_rssi, bool heart_rate_online,
    const char *wifi_ip_text);
const char *gateway_config_wifi_ssid_text(void);
const char *gateway_config_mqtt_broker_text(void);

#ifdef __cplusplus
}
#endif

#endif
