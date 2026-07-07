#include "gateway_config.h"

#include <stdio.h>
#include <string.h>

#include "nv.h"
#include "securec.h"
#include "soc_osal.h"

#define GATEWAY_CONFIG_LOG          "[gateway_cfg]"
#define GATEWAY_CONFIG_NV_KEY       0x5001
#define GATEWAY_CONFIG_MAGIC        0x53454757U
#define GATEWAY_CONFIG_VERSION      1U
#define GATEWAY_CONFIG_MAX_FRAGS    8U
#define GATEWAY_CONFIG_FRAG_MAX     (GATEWAY_FRAME_MAX_PAYLOAD_LEN - 3U)
#define GATEWAY_CONFIG_TLV_BUF_MAX  1200U

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint32_t crc;
    gateway_runtime_config_t config;
} gateway_config_nv_record_t;

static gateway_runtime_config_t g_config;
static uint32_t g_revision = 1;
static bool g_nv_inited = false;
static uint8_t g_frag_total = 0;
static uint8_t g_frag_received = 0;
static uint8_t g_frag_len[GATEWAY_CONFIG_MAX_FRAGS];
static uint8_t g_frag_data[GATEWAY_CONFIG_MAX_FRAGS][GATEWAY_CONFIG_FRAG_MAX];
/* BLE 写回调运行在 bt_service 任务里，栈只有 4KB；配网解析的大缓冲不能放栈上。 */
static uint8_t g_apply_tlv_buf[GATEWAY_CONFIG_TLV_BUF_MAX];
static gateway_runtime_config_t g_apply_config;
static gateway_config_nv_record_t g_save_record;

static uint32_t gateway_config_crc32(const uint8_t *data, uint32_t len)
{
    uint32_t crc = 2166136261U;

    if (data == NULL) {
        return 0;
    }
    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        crc *= 16777619U;
    }
    return crc;
}

static void gateway_config_clear_fragments(void)
{
    (void)memset_s(g_frag_len, sizeof(g_frag_len), 0, sizeof(g_frag_len));
    (void)memset_s(g_frag_data, sizeof(g_frag_data), 0, sizeof(g_frag_data));
    g_frag_total = 0;
    g_frag_received = 0;
}

static void gateway_config_set_default_topics(gateway_runtime_config_t *config)
{
    if (config == NULL) {
        return;
    }
    if (config->mqtt_report_topic[0] == '\0') {
        (void)snprintf(config->mqtt_report_topic, sizeof(config->mqtt_report_topic), "gateway/ws63/report");
    }
    if (config->mqtt_command_topic[0] == '\0') {
        (void)snprintf(config->mqtt_command_topic, sizeof(config->mqtt_command_topic), "gateway/ws63/cmd/#");
    }
    if (config->qos > 2U) {
        config->qos = 1U;
    }
}

static bool gateway_config_validate(gateway_runtime_config_t *config)
{
    if (config == NULL) {
        return false;
    }
    gateway_config_set_default_topics(config);
    config->valid = (config->wifi_ssid[0] != '\0') ||
        (config->mqtt_broker[0] != '\0' && config->mqtt_client_id[0] != '\0');
    return config->valid;
}

static bool gateway_config_record_has_wifi(const gateway_runtime_config_t *config)
{
    return config != NULL && config->wifi_ssid[0] != '\0';
}

static bool gateway_config_record_has_mqtt(const gateway_runtime_config_t *config)
{
    return config != NULL && config->mqtt_broker[0] != '\0' && config->mqtt_client_id[0] != '\0';
}

static bool gateway_config_copy_tlv_string(char *dst, uint32_t dst_size, const uint8_t *src, uint8_t len)
{
    if (dst == NULL || src == NULL || dst_size == 0 || len >= dst_size) {
        return false;
    }
    (void)memset_s(dst, dst_size, 0, dst_size);
    if (len > 0 && memcpy_s(dst, dst_size, src, len) != EOK) {
        return false;
    }
    dst[len] = '\0';
    return true;
}

static bool gateway_config_parse_tlvs(const uint8_t *data, uint16_t len, gateway_runtime_config_t *out_config)
{
    uint16_t pos = 0;

    if (data == NULL || out_config == NULL || len == 0) {
        return false;
    }

    if (g_config.valid) {
        *out_config = g_config;
    } else {
        (void)memset_s(out_config, sizeof(*out_config), 0, sizeof(*out_config));
        out_config->qos = 1;
    }

    while (pos < len) {
        uint8_t type;
        uint8_t tlv_len;
        const uint8_t *value;

        if ((uint16_t)(pos + 2U) > len) {
            return false;
        }
        type = data[pos++];
        tlv_len = data[pos++];
        if ((uint16_t)(pos + tlv_len) > len) {
            return false;
        }
        value = &data[pos];
        pos = (uint16_t)(pos + tlv_len);

        switch (type) {
            case GATEWAY_CONFIG_TLV_WIFI_SSID:
                if (!gateway_config_copy_tlv_string(out_config->wifi_ssid, sizeof(out_config->wifi_ssid),
                    value, tlv_len)) {
                    return false;
                }
                break;
            case GATEWAY_CONFIG_TLV_WIFI_PSK:
                if (!gateway_config_copy_tlv_string(out_config->wifi_psk, sizeof(out_config->wifi_psk),
                    value, tlv_len)) {
                    return false;
                }
                break;
            case GATEWAY_CONFIG_TLV_MQTT_BROKER:
                if (!gateway_config_copy_tlv_string(out_config->mqtt_broker, sizeof(out_config->mqtt_broker),
                    value, tlv_len)) {
                    return false;
                }
                break;
            case GATEWAY_CONFIG_TLV_MQTT_CLIENT_ID:
                if (!gateway_config_copy_tlv_string(out_config->mqtt_client_id, sizeof(out_config->mqtt_client_id),
                    value, tlv_len)) {
                    return false;
                }
                break;
            case GATEWAY_CONFIG_TLV_MQTT_USERNAME:
                if (!gateway_config_copy_tlv_string(out_config->mqtt_username, sizeof(out_config->mqtt_username),
                    value, tlv_len)) {
                    return false;
                }
                break;
            case GATEWAY_CONFIG_TLV_MQTT_PASSWORD:
                if (!gateway_config_copy_tlv_string(out_config->mqtt_password, sizeof(out_config->mqtt_password),
                    value, tlv_len)) {
                    return false;
                }
                break;
            case GATEWAY_CONFIG_TLV_REPORT_TOPIC:
                if (!gateway_config_copy_tlv_string(out_config->mqtt_report_topic,
                    sizeof(out_config->mqtt_report_topic), value, tlv_len)) {
                    return false;
                }
                break;
            case GATEWAY_CONFIG_TLV_COMMAND_TOPIC:
                if (!gateway_config_copy_tlv_string(out_config->mqtt_command_topic,
                    sizeof(out_config->mqtt_command_topic), value, tlv_len)) {
                    return false;
                }
                break;
            case GATEWAY_CONFIG_TLV_QOS:
                if (tlv_len < 1U || value[0] > 2U) {
                    return false;
                }
                out_config->qos = value[0];
                break;
            default:
                break;
        }
    }

    return gateway_config_validate(out_config);
}

static uint8_t gateway_config_apply_fragments(void)
{
    uint16_t pos = 0;

    for (uint8_t i = 0; i < g_frag_total; i++) {
        if (g_frag_len[i] == 0U || (uint16_t)(pos + g_frag_len[i]) > sizeof(g_apply_tlv_buf)) {
            return GATEWAY_CONFIG_ACK_TOO_LARGE;
        }
        if (memcpy_s(&g_apply_tlv_buf[pos], sizeof(g_apply_tlv_buf) - pos, g_frag_data[i], g_frag_len[i]) != EOK) {
            return GATEWAY_CONFIG_ACK_PARSE_FAIL;
        }
        pos = (uint16_t)(pos + g_frag_len[i]);
    }

    if (!gateway_config_parse_tlvs(g_apply_tlv_buf, pos, &g_apply_config)) {
        return GATEWAY_CONFIG_ACK_PARSE_FAIL;
    }
    if (gateway_config_save(&g_apply_config) != ERRCODE_SUCC) {
        return GATEWAY_CONFIG_ACK_SAVE_FAIL;
    }
    return GATEWAY_CONFIG_ACK_OK;
}

void gateway_config_init(void)
{
    gateway_config_nv_record_t record;
    uint16_t len = 0;
    errcode_t ret;

    if (!g_nv_inited) {
        uapi_nv_init();
        g_nv_inited = true;
    }

    (void)memset_s(&record, sizeof(record), 0, sizeof(record));
    ret = uapi_nv_read(GATEWAY_CONFIG_NV_KEY, sizeof(record), &len, (uint8_t *)&record);
    if (ret != ERRCODE_SUCC || len != sizeof(record) ||
        record.magic != GATEWAY_CONFIG_MAGIC ||
        record.version != GATEWAY_CONFIG_VERSION ||
        record.size != sizeof(record.config) ||
        record.crc != gateway_config_crc32((const uint8_t *)&record.config, sizeof(record.config)) ||
        !gateway_config_validate(&record.config)) {
        (void)memset_s(&g_config, sizeof(g_config), 0, sizeof(g_config));
        g_config.qos = 1;
        g_config.valid = false;
        osal_printk("%s no valid NV config ret=0x%08X len=%u\r\n", GATEWAY_CONFIG_LOG, ret, len);
        return;
    }

    record.config.revision = g_revision++;
    g_config = record.config;
    osal_printk("%s NV config loaded ssid=%s broker=%s client=%s\r\n",
        GATEWAY_CONFIG_LOG, g_config.wifi_ssid, g_config.mqtt_broker, g_config.mqtt_client_id);
}

bool gateway_config_get(gateway_runtime_config_t *out_config)
{
    if (out_config == NULL || !g_config.valid) {
        return false;
    }
    *out_config = g_config;
    return true;
}

bool gateway_config_is_valid(void)
{
    return g_config.valid;
}

bool gateway_config_has_wifi(void)
{
    return gateway_config_record_has_wifi(&g_config);
}

bool gateway_config_has_mqtt(void)
{
    return gateway_config_record_has_mqtt(&g_config);
}

uint32_t gateway_config_revision(void)
{
    return g_config.revision;
}

errcode_t gateway_config_save(const gateway_runtime_config_t *config)
{
    errcode_t ret;

    if (config == NULL) {
        return ERRCODE_INVALID_PARAM;
    }

    (void)memset_s(&g_save_record, sizeof(g_save_record), 0, sizeof(g_save_record));
    g_save_record.magic = GATEWAY_CONFIG_MAGIC;
    g_save_record.version = GATEWAY_CONFIG_VERSION;
    g_save_record.size = sizeof(g_save_record.config);
    g_save_record.config = *config;
    g_save_record.config.revision = g_revision++;
    if (!gateway_config_validate(&g_save_record.config)) {
        return ERRCODE_INVALID_PARAM;
    }
    g_save_record.crc = gateway_config_crc32((const uint8_t *)&g_save_record.config, sizeof(g_save_record.config));

    ret = uapi_nv_write(GATEWAY_CONFIG_NV_KEY, (const uint8_t *)&g_save_record, sizeof(g_save_record));
    if (ret == ERRCODE_SUCC) {
        (void)uapi_nv_flush();
        g_config = g_save_record.config;
        osal_printk("%s saved ssid=%s broker=%s client=%s\r\n",
            GATEWAY_CONFIG_LOG, g_config.wifi_ssid, g_config.mqtt_broker, g_config.mqtt_client_id);
    } else {
        osal_printk("%s save failed ret=0x%08X\r\n", GATEWAY_CONFIG_LOG, ret);
    }
    return ret;
}

uint8_t gateway_config_handle_fragment(const uint8_t *payload, uint8_t payload_len, bool *applied)
{
    uint8_t seq;
    uint8_t total;
    uint8_t flags;
    uint8_t frag_len;
    uint8_t status;

    if (applied != NULL) {
        *applied = false;
    }
    if (payload == NULL || payload_len < 3U) {
        return GATEWAY_CONFIG_ACK_BAD_ARG;
    }

    seq = payload[0];
    total = payload[1];
    flags = payload[2];
    frag_len = (uint8_t)(payload_len - 3U);
    if ((flags & 0x01U) != 0U || g_frag_total == 0U || total != g_frag_total || seq == 0U) {
        gateway_config_clear_fragments();
        g_frag_total = total;
    }
    if (total == 0U || total > GATEWAY_CONFIG_MAX_FRAGS || seq >= total || frag_len > GATEWAY_CONFIG_FRAG_MAX) {
        gateway_config_clear_fragments();
        return GATEWAY_CONFIG_ACK_BAD_SEQ;
    }
    if (frag_len == 0U) {
        gateway_config_clear_fragments();
        return GATEWAY_CONFIG_ACK_BAD_ARG;
    }

    if (g_frag_len[seq] == 0U) {
        g_frag_received++;
    }
    g_frag_len[seq] = frag_len;
    if (memcpy_s(g_frag_data[seq], sizeof(g_frag_data[seq]), &payload[3], frag_len) != EOK) {
        gateway_config_clear_fragments();
        return GATEWAY_CONFIG_ACK_PARSE_FAIL;
    }

    osal_printk("%s rx fragment %u/%u len=%u flags=0x%02X\r\n",
        GATEWAY_CONFIG_LOG, seq + 1U, total, frag_len, flags);

    if (g_frag_received < g_frag_total) {
        return GATEWAY_CONFIG_ACK_OK;
    }

    status = gateway_config_apply_fragments();
    gateway_config_clear_fragments();
    if (status == GATEWAY_CONFIG_ACK_OK && applied != NULL) {
        *applied = true;
    }
    return status;
}

static uint8_t gateway_config_append_text_tlv(uint8_t *payload, uint8_t payload_size,
    uint8_t pos, uint8_t type, const char *text)
{
    uint8_t len;

    if (payload == NULL || text == NULL) {
        return pos;
    }
    len = (uint8_t)strnlen(text, 255);
    if ((uint16_t)pos + 2U + len > payload_size) {
        return pos;
    }
    payload[pos++] = type;
    payload[pos++] = len;
    if (len > 0) {
        (void)memcpy_s(&payload[pos], payload_size - pos, text, len);
        pos = (uint8_t)(pos + len);
    }
    return pos;
}

uint8_t gateway_config_build_status_payload(uint8_t *payload, uint8_t payload_size,
    bool wifi_online, bool mqtt_online, bool ble_connected, bool gesture_auto_enabled)
{
    return gateway_config_build_status_payload_ex(payload, payload_size, wifi_online, mqtt_online,
        ble_connected, gesture_auto_enabled, false, 0, 0, false, NULL);
}

uint8_t gateway_config_build_status_payload_ex(uint8_t *payload, uint8_t payload_size,
    bool wifi_online, bool mqtt_online, bool ble_connected, bool gesture_auto_enabled,
    bool sd_ready, uint8_t heart_rate_bpm, int8_t heart_rate_rssi, bool heart_rate_online,
    const char *wifi_ip_text)
{
    uint8_t pos = 0;

    if (payload == NULL || payload_size < 10U) {
        return 0;
    }
    payload[pos++] = g_config.valid ? 1U : 0U;
    payload[pos++] = wifi_online ? 1U : 0U;
    payload[pos++] = mqtt_online ? 1U : 0U;
    payload[pos++] = ble_connected ? 1U : 0U;
    payload[pos++] = gesture_auto_enabled ? 1U : 0U;
    payload[pos++] = g_config.qos;
    payload[pos++] = sd_ready ? 1U : 0U;
    payload[pos++] = heart_rate_online ? 1U : 0U;
    payload[pos++] = heart_rate_bpm;
    payload[pos++] = (uint8_t)heart_rate_rssi;
    pos = gateway_config_append_text_tlv(payload, payload_size, pos,
        GATEWAY_CONFIG_TLV_WIFI_SSID, g_config.wifi_ssid);
    pos = gateway_config_append_text_tlv(payload, payload_size, pos,
        GATEWAY_CONFIG_TLV_MQTT_BROKER, g_config.mqtt_broker);
    pos = gateway_config_append_text_tlv(payload, payload_size, pos,
        GATEWAY_CONFIG_TLV_MQTT_CLIENT_ID, g_config.mqtt_client_id);
    pos = gateway_config_append_text_tlv(payload, payload_size, pos,
        GATEWAY_CONFIG_TLV_WIFI_IP, wifi_ip_text);
    return pos;
}

const char *gateway_config_wifi_ssid_text(void)
{
    return gateway_config_has_wifi() ? g_config.wifi_ssid : "Not configured";
}

const char *gateway_config_mqtt_broker_text(void)
{
    return gateway_config_has_mqtt() ? g_config.mqtt_broker : "Not configured";
}
