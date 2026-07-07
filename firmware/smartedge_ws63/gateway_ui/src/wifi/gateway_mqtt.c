#include "gateway_mqtt.h"

#include <stdio.h>
#include <string.h>

#include "MQTTClient.h"
#include "MQTTClientPersistence.h"
#include "gateway_config.h"
#include "gateway_wifi.h"
#include "securec.h"
#include "soc_osal.h"

#ifndef CONFIG_GATEWAY_MQTT_ENABLE
#define CONFIG_GATEWAY_MQTT_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_MQTT_WIFI_SSID
#define CONFIG_GATEWAY_MQTT_WIFI_SSID ""
#endif

#ifndef CONFIG_GATEWAY_MQTT_WIFI_PSK
#define CONFIG_GATEWAY_MQTT_WIFI_PSK ""
#endif

#ifndef CONFIG_GATEWAY_MQTT_BROKER_URI
#define CONFIG_GATEWAY_MQTT_BROKER_URI ""
#endif

#ifndef CONFIG_GATEWAY_MQTT_CLIENT_ID
#define CONFIG_GATEWAY_MQTT_CLIENT_ID "ws63_gateway"
#endif

#ifndef CONFIG_GATEWAY_MQTT_USERNAME
#define CONFIG_GATEWAY_MQTT_USERNAME ""
#endif

#ifndef CONFIG_GATEWAY_MQTT_PASSWORD
#define CONFIG_GATEWAY_MQTT_PASSWORD ""
#endif

#ifndef CONFIG_GATEWAY_MQTT_REPORT_TOPIC
#define CONFIG_GATEWAY_MQTT_REPORT_TOPIC "gateway/ws63/report"
#endif

#ifndef CONFIG_GATEWAY_MQTT_COMMAND_TOPIC
#define CONFIG_GATEWAY_MQTT_COMMAND_TOPIC "gateway/ws63/cmd/#"
#endif

#ifndef CONFIG_GATEWAY_MQTT_QOS
#define CONFIG_GATEWAY_MQTT_QOS 1
#endif

#define GATEWAY_MQTT_LOG             "[gateway_mqtt]"
#define GATEWAY_MQTT_TASK_STACK_SIZE 0x1800  /* 6KB, 原8KB */
#define GATEWAY_MQTT_TASK_PRIO       24
#define GATEWAY_MQTT_QUEUE_LEN       2
#define GATEWAY_MQTT_TOPIC_MAX       192
#define GATEWAY_MQTT_PAYLOAD_MAX     768
#define GATEWAY_MQTT_REQUEST_ID_MAX  64
#define GATEWAY_MQTT_READY_POLL_MS   100
#define GATEWAY_MQTT_TIMEOUT_MS      10000L

typedef enum {
    GATEWAY_MQTT_MSG_REPORT = 1,
    GATEWAY_MQTT_MSG_COMMAND_RESPONSE,
    GATEWAY_MQTT_MSG_RECONNECT,
} gateway_mqtt_msg_type_t;

typedef struct {
    gateway_mqtt_msg_type_t type;
    char topic[GATEWAY_MQTT_TOPIC_MAX];
    char payload[GATEWAY_MQTT_PAYLOAD_MAX];
} gateway_mqtt_msg_t;

static unsigned long g_mqtt_queue;
static volatile bool g_mqtt_queue_ready = false;
static volatile bool g_mqtt_started = false;
static volatile bool g_mqtt_connected = false;
static MQTTClient g_mqtt_client;
static gateway_mqtt_command_cb_t g_command_callback = NULL;
static gateway_runtime_config_t g_active_config;
static uint32_t g_active_config_revision = 0;
static volatile bool g_reconnect_requested = false;

extern int MQTTClient_init(void);

static int gateway_mqtt_publish_payload_to_topic(const char *topic, const char *payload);

static bool gateway_mqtt_string_is_set(const char *value)
{
    return value != NULL && value[0] != '\0';
}

static bool gateway_mqtt_has_config(void)
{
    gateway_runtime_config_t runtime_config;

    if (gateway_config_get(&runtime_config)) {
        return runtime_config.wifi_ssid[0] != '\0' ||
            (runtime_config.mqtt_broker[0] != '\0' && runtime_config.mqtt_client_id[0] != '\0');
    }
    return gateway_mqtt_string_is_set(CONFIG_GATEWAY_MQTT_WIFI_SSID) ||
        (gateway_mqtt_string_is_set(CONFIG_GATEWAY_MQTT_BROKER_URI) &&
        gateway_mqtt_string_is_set(CONFIG_GATEWAY_MQTT_CLIENT_ID));
}

static void gateway_mqtt_load_config(gateway_runtime_config_t *config)
{
    if (config == NULL) {
        return;
    }
    (void)memset_s(config, sizeof(*config), 0, sizeof(*config));
    if (gateway_config_get(config)) {
        return;
    }
    config->valid = gateway_mqtt_string_is_set(CONFIG_GATEWAY_MQTT_WIFI_SSID) ||
        (gateway_mqtt_string_is_set(CONFIG_GATEWAY_MQTT_BROKER_URI) &&
        gateway_mqtt_string_is_set(CONFIG_GATEWAY_MQTT_CLIENT_ID));
    config->revision = 0;
    config->qos = CONFIG_GATEWAY_MQTT_QOS;
    (void)snprintf(config->wifi_ssid, sizeof(config->wifi_ssid), "%s", CONFIG_GATEWAY_MQTT_WIFI_SSID);
    (void)snprintf(config->wifi_psk, sizeof(config->wifi_psk), "%s", CONFIG_GATEWAY_MQTT_WIFI_PSK);
    (void)snprintf(config->mqtt_broker, sizeof(config->mqtt_broker), "%s", CONFIG_GATEWAY_MQTT_BROKER_URI);
    (void)snprintf(config->mqtt_client_id, sizeof(config->mqtt_client_id), "%s", CONFIG_GATEWAY_MQTT_CLIENT_ID);
    (void)snprintf(config->mqtt_username, sizeof(config->mqtt_username), "%s", CONFIG_GATEWAY_MQTT_USERNAME);
    (void)snprintf(config->mqtt_password, sizeof(config->mqtt_password), "%s", CONFIG_GATEWAY_MQTT_PASSWORD);
    (void)snprintf(config->mqtt_report_topic, sizeof(config->mqtt_report_topic), "%s", CONFIG_GATEWAY_MQTT_REPORT_TOPIC);
    (void)snprintf(config->mqtt_command_topic, sizeof(config->mqtt_command_topic), "%s", CONFIG_GATEWAY_MQTT_COMMAND_TOPIC);
}

static void gateway_mqtt_delivered(void *context, MQTTClient_deliveryToken token)
{
    (void)context;
    osal_printk("%s delivered token=%d\r\n", GATEWAY_MQTT_LOG, token);
}

static void gateway_mqtt_connection_lost(void *context, char *cause)
{
    (void)context;
    g_mqtt_connected = false;
    osal_printk("%s connection lost: %s\r\n", GATEWAY_MQTT_LOG, (cause != NULL) ? cause : "unknown");
}

static const char *gateway_mqtt_get_device_id(void)
{
    if (g_active_config.mqtt_username[0] != '\0') {
        return g_active_config.mqtt_username;
    }
    if (g_active_config.mqtt_client_id[0] != '\0') {
        return g_active_config.mqtt_client_id;
    }
    return CONFIG_GATEWAY_MQTT_CLIENT_ID;
}

static bool gateway_mqtt_extract_request_id(const char *topic, char *request_id, size_t request_id_len)
{
    const char *key = "request_id=";
    const char *pos;
    size_t copied = 0;

    if (topic == NULL || request_id == NULL || request_id_len == 0) {
        return false;
    }

    pos = strstr(topic, key);
    if (pos == NULL) {
        request_id[0] = '\0';
        return false;
    }

    pos += strlen(key);
    while (*pos != '\0' && *pos != '/' && *pos != '&' && copied < (request_id_len - 1)) {
        request_id[copied++] = *pos++;
    }
    request_id[copied] = '\0';
    return copied > 0;
}

static void gateway_mqtt_build_command_response_payload(bool ok, const char *detail,
    char *payload, size_t payload_len)
{
    if (payload == NULL || payload_len == 0) {
        return;
    }

    (void)snprintf(payload, payload_len,
        "{\"result_code\":%u,\"response_name\":\"COMMAND_RESPONSE\",\"paras\":{\"result\":\"%s\",\"detail\":\"%s\"}}",
        ok ? 0U : 1U,
        ok ? "success" : "failed",
        (detail != NULL && detail[0] != '\0') ? detail : (ok ? "node_success" : "node_failed"));
}

static void gateway_mqtt_send_command_response(const char *command_topic, bool ok, const char *detail)
{
    gateway_mqtt_msg_t msg;
    char request_id[GATEWAY_MQTT_REQUEST_ID_MAX];
    int ret;

    if (!g_mqtt_queue_ready || !gateway_mqtt_extract_request_id(command_topic, request_id, sizeof(request_id))) {
        osal_printk("%s skip command response: no request_id topic=%s\r\n",
            GATEWAY_MQTT_LOG, (command_topic != NULL) ? command_topic : "");
        return;
    }

    (void)memset_s(&msg, sizeof(msg), 0, sizeof(msg));
    msg.type = GATEWAY_MQTT_MSG_COMMAND_RESPONSE;
    (void)snprintf(msg.topic, sizeof(msg.topic),
        "$oc/devices/%s/sys/commands/response/request_id=%s",
        gateway_mqtt_get_device_id(), request_id);
    gateway_mqtt_build_command_response_payload(ok, detail, msg.payload, sizeof(msg.payload));

    ret = osal_msg_queue_write_copy(g_mqtt_queue, &msg, sizeof(msg), 0);
    if (ret != OSAL_SUCCESS) {
        osal_printk("%s command response queue full ret=0x%08X\r\n", GATEWAY_MQTT_LOG, ret);
        (void)gateway_mqtt_publish_payload_to_topic(msg.topic, msg.payload);
    } else {
        osal_printk("%s command response queued ok=%u request_id=%s\r\n",
            GATEWAY_MQTT_LOG, ok ? 1U : 0U, request_id);
    }
}

static int gateway_mqtt_message_arrived(void *context, char *topic_name, int topic_len, MQTTClient_message *message)
{
    char payload[GATEWAY_MQTT_PAYLOAD_MAX];
    char result_detail[64] = "unknown_command";
    int copy_len;
    bool command_ok = false;

    (void)context;
    (void)topic_len;

    if (message == NULL || message->payload == NULL) {
        return 1;
    }

    copy_len = (message->payloadlen >= (int)sizeof(payload)) ? ((int)sizeof(payload) - 1) : message->payloadlen;
    if (copy_len > 0) {
        (void)memcpy_s(payload, sizeof(payload), message->payload, (size_t)copy_len);
    }
    payload[copy_len] = '\0';

    osal_printk("%s rx topic=%s payload=%s\r\n",
        GATEWAY_MQTT_LOG, (topic_name != NULL) ? topic_name : "", payload);
    if (g_command_callback != NULL) {
        command_ok = g_command_callback((topic_name != NULL) ? topic_name : "", payload,
            result_detail, sizeof(result_detail));
    }
    gateway_mqtt_send_command_response((topic_name != NULL) ? topic_name : "", command_ok, result_detail);

    MQTTClient_freeMessage(&message);
    MQTTClient_free(topic_name);
    return 1;
}

static int gateway_mqtt_connect(void)
{
    MQTTClient_connectOptions conn_opts = MQTTClient_connectOptions_initializer;
    int rc;

    osal_printk("%s connect broker=%s client=%s\r\n",
        GATEWAY_MQTT_LOG, g_active_config.mqtt_broker, g_active_config.mqtt_client_id);
    MQTTClient_init();
    MQTTClient_create(&g_mqtt_client, g_active_config.mqtt_broker, g_active_config.mqtt_client_id,
        MQTTCLIENT_PERSISTENCE_NONE, NULL);

    conn_opts.keepAliveInterval = 120;
    conn_opts.cleansession = 1;
    if (g_active_config.mqtt_username[0] != '\0') {
        conn_opts.username = g_active_config.mqtt_username;
        conn_opts.password = g_active_config.mqtt_password;
    }

    MQTTClient_setCallbacks(g_mqtt_client, NULL, gateway_mqtt_connection_lost,
        gateway_mqtt_message_arrived, gateway_mqtt_delivered);

    rc = MQTTClient_connect(g_mqtt_client, &conn_opts);
    if (rc != MQTTCLIENT_SUCCESS) {
        osal_printk("%s connect failed rc=%d\r\n", GATEWAY_MQTT_LOG, rc);
        return -1;
    }

    rc = MQTTClient_subscribe(g_mqtt_client, g_active_config.mqtt_command_topic, g_active_config.qos);
    if (rc != MQTTCLIENT_SUCCESS) {
        osal_printk("%s subscribe failed rc=%d topic=%s\r\n",
            GATEWAY_MQTT_LOG, rc, g_active_config.mqtt_command_topic);
        return -1;
    }

    g_mqtt_connected = true;
    osal_printk("%s connected, report_topic=%s cmd_topic=%s\r\n",
        GATEWAY_MQTT_LOG, g_active_config.mqtt_report_topic, g_active_config.mqtt_command_topic);
    return 0;
}

static int gateway_mqtt_publish_payload_to_topic(const char *topic, const char *payload)
{
    MQTTClient_message pubmsg = MQTTClient_message_initializer;
    MQTTClient_deliveryToken token;
    int rc;

    if (!g_mqtt_connected || topic == NULL || payload == NULL) {
        return -1;
    }

    pubmsg.payload = (void *)payload;
    pubmsg.payloadlen = (int)strlen(payload);
    pubmsg.qos = g_active_config.qos;
    pubmsg.retained = 0;
    rc = MQTTClient_publishMessage(g_mqtt_client, topic, &pubmsg, &token);
    if (rc != MQTTCLIENT_SUCCESS) {
        osal_printk("%s publish failed rc=%d topic=%s\r\n", GATEWAY_MQTT_LOG, rc, topic);
        return -1;
    }
    (void)MQTTClient_waitForCompletion(g_mqtt_client, token, GATEWAY_MQTT_TIMEOUT_MS);
    osal_printk("%s publish ok topic=%s payload=%s\r\n", GATEWAY_MQTT_LOG, topic, payload);
    return 0;
}

static int gateway_mqtt_publish_payload(const char *payload)
{
    return gateway_mqtt_publish_payload_to_topic(g_active_config.mqtt_report_topic, payload);
}

static void gateway_mqtt_disconnect_current(void)
{
    if (g_mqtt_client != NULL) {
        if (MQTTClient_isConnected(g_mqtt_client)) {
            (void)MQTTClient_disconnect(g_mqtt_client, 1000);
        }
        MQTTClient_destroy(&g_mqtt_client);
    }
    g_mqtt_client = NULL;
    g_mqtt_connected = false;
}

static bool gateway_mqtt_prepare_connection(void)
{
    gateway_runtime_config_t next_config;
    bool has_wifi;
    bool has_mqtt;

    gateway_mqtt_load_config(&next_config);
    if (!next_config.valid) {
        return false;
    }
    if (g_mqtt_connected && next_config.revision == g_active_config_revision) {
        return true;
    }

    gateway_mqtt_disconnect_current();
    g_active_config = next_config;
    g_active_config_revision = next_config.revision;

    has_wifi = gateway_mqtt_string_is_set(g_active_config.wifi_ssid);
    has_mqtt = gateway_mqtt_string_is_set(g_active_config.mqtt_broker) &&
        gateway_mqtt_string_is_set(g_active_config.mqtt_client_id);
    if (!has_wifi) {
        gateway_wifi_disconnect();
        osal_printk("%s no WiFi config, MQTT skipped\r\n", GATEWAY_MQTT_LOG);
        return false;
    }

    gateway_wifi_disconnect();
    if (gateway_wifi_connect(g_active_config.wifi_ssid, g_active_config.wifi_psk) != 0) {
        osal_printk("%s wifi connect failed\r\n", GATEWAY_MQTT_LOG);
        return false;
    }
    if (!has_mqtt) {
        osal_printk("%s WiFi-only config applied, MQTT skipped\r\n", GATEWAY_MQTT_LOG);
        return true;
    }
    if (gateway_mqtt_connect() != 0) {
        gateway_mqtt_disconnect_current();
        return false;
    }
    return true;
}

static void *gateway_mqtt_task(const char *arg)
{
    gateway_mqtt_msg_t msg;
    unsigned int msg_size;
    int ret;

    (void)arg;

    (void)gateway_mqtt_prepare_connection();

    while (1) {
        msg_size = sizeof(msg);
        ret = osal_msg_queue_read_copy(g_mqtt_queue, &msg, &msg_size, 1000);
        if (ret != OSAL_SUCCESS) {
            bool has_active_wifi = gateway_mqtt_string_is_set(g_active_config.wifi_ssid);
            bool has_active_mqtt = gateway_mqtt_string_is_set(g_active_config.mqtt_broker) &&
                gateway_mqtt_string_is_set(g_active_config.mqtt_client_id);
            if (g_reconnect_requested || gateway_config_revision() != g_active_config_revision ||
                (has_active_wifi && !gateway_wifi_is_connected()) ||
                (has_active_mqtt && !g_mqtt_connected)) {
                g_reconnect_requested = false;
                (void)gateway_mqtt_prepare_connection();
            }
            continue;
        }

        if (msg.type == GATEWAY_MQTT_MSG_RECONNECT) {
            g_reconnect_requested = false;
            (void)gateway_mqtt_prepare_connection();
        } else if (msg.type == GATEWAY_MQTT_MSG_REPORT) {
            (void)gateway_mqtt_publish_payload(msg.payload);
        } else if (msg.type == GATEWAY_MQTT_MSG_COMMAND_RESPONSE) {
            (void)gateway_mqtt_publish_payload_to_topic(msg.topic, msg.payload);
        }
    }

    return NULL;
}

static void gateway_mqtt_build_state_payload(const gateway_ui_state_t *state, char *buf, size_t len)
{
    if (state == NULL || buf == NULL || len == 0) {
        return;
    }

    (void)snprintf(buf, len,
        "{\"services\":[{\"service_id\":\"gateway\",\"properties\":{"
        "\"online_devices\":%u,"
        "\"sle_online\":%u,"
        "\"wifi_online\":%u,"
        "\"radar_present\":%u,"
        "\"radar_target_count\":%u,"
        "\"radar_nearest_cm\":%d,"
        "\"light_online\":%u,"
        "\"light_on\":%u,"
        "\"light_brightness\":%u,"
        "\"light_cct\":%u,"
        "\"light_rgb_online\":%u,"
        "\"light_rgb_on\":%u,"
        "\"light_rgb_brightness\":%u,"
        "\"light_rgb_r\":%u,"
        "\"light_rgb_g\":%u,"
        "\"light_rgb_b\":%u,"
        "\"light_rgb_effect\":%u,"
        "\"env_temp_tenths\":%u,"
        "\"env_hum_tenths\":%u,"
        "\"env_light_lux\":%u,"
        "\"pm25_ugm3\":%u,"
        "\"uv_index\":%u,"
        "\"pressure_pa\":%d,"
        "\"appliance_online\":%u,"
        "\"appliance_relay_mask\":%u,"
        "\"appliance_ir_slot_mask\":%u,"
        "\"security_online\":%u,"
        "\"security_door_open\":%u,"
        "\"security_water_alarm\":%u,"
        "\"security_smoke_alarm\":%u,"
        "\"security_button_alarm\":%u,"
        "\"security_armed\":%u,"
        "\"security_alarm_active\":%u,"
        "\"security_alarm_type\":%u,"
        "\"security_alarm_level\":%u,"
        "\"heart_rate_bpm\":%u,"
        "\"heart_rate_online\":%u,"
        "\"heart_rate_enabled\":%u,"
        "\"sd_present\":%u,"
        "\"sd_ready\":%u,"
        "\"sd_storage_ready\":%u,"
        "\"gesture_ready\":%u,"
        "\"gesture_last\":%u,"
        "\"audio_pwm_ready\":%u,"
        "\"audio_pwm_active\":%u,"
        "\"http_enabled\":%u,"
        "\"peripheral_test_enabled\":%u,"
        "\"tricolor_on\":%u,"
        "\"buzzer_busy\":%u"
        "}}]}",
        state->online_devices,
        state->sle_online ? 1U : 0U,
        state->wifi_online ? 1U : 0U,
        state->radar_present ? 1U : 0U,
        state->radar_target_count,
        state->radar_nearest_cm,
        state->light_online ? 1U : 0U,
        state->light_on ? 1U : 0U,
        state->light_brightness,
        state->light_cct_percent,
        state->light_rgb_online ? 1U : 0U,
        state->light_rgb_on ? 1U : 0U,
        state->light_rgb_brightness,
        state->light_rgb_r,
        state->light_rgb_g,
        state->light_rgb_b,
        state->light_rgb_effect,
        state->env_temperature_tenths,
        state->env_humidity_tenths,
        state->env_light_lux,
        state->pm25_ugm3,
        state->uv_index,
        state->pressure_pa,
        state->appliance_online ? 1U : 0U,
        state->appliance_relay_mask,
        state->appliance_ir_slot_mask,
        state->security_online ? 1U : 0U,
        state->security_door_open ? 1U : 0U,
        state->security_water_alarm ? 1U : 0U,
        state->security_smoke_alarm ? 1U : 0U,
        state->security_button_alarm ? 1U : 0U,
        state->security_armed ? 1U : 0U,
        state->security_alarm_active ? 1U : 0U,
        state->security_alarm_type,
        state->security_alarm_level,
        state->heart_rate_bpm,
        state->heart_rate_online ? 1U : 0U,
        state->heart_rate_enabled ? 1U : 0U,
        state->sd_present ? 1U : 0U,
        state->sd_ready ? 1U : 0U,
        state->sd_storage_ready ? 1U : 0U,
        state->gesture_ready ? 1U : 0U,
        state->gesture_last,
        state->audio_pwm_ready ? 1U : 0U,
        state->audio_pwm_active ? 1U : 0U,
        state->http_enabled ? 1U : 0U,
        state->peripheral_test_enabled ? 1U : 0U,
        state->rgb_on ? 1U : 0U,
        state->buzzer_busy ? 1U : 0U);
}

void gateway_mqtt_start(void)
{
#if CONFIG_GATEWAY_MQTT_ENABLE
    osal_task *task_handle = NULL;
    int ret;

    if (g_mqtt_started) {
        return;
    }

    ret = osal_msg_queue_create("gw_mqtt", GATEWAY_MQTT_QUEUE_LEN, &g_mqtt_queue, 0, sizeof(gateway_mqtt_msg_t));
    if (ret != OSAL_SUCCESS) {
        osal_printk("%s queue create failed ret=0x%08X\r\n", GATEWAY_MQTT_LOG, ret);
        return;
    }
    g_mqtt_queue_ready = true;

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)gateway_mqtt_task, NULL,
        "GatewayMqtt", GATEWAY_MQTT_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        (void)osal_kthread_set_priority(task_handle, GATEWAY_MQTT_TASK_PRIO);
        g_mqtt_started = true;
    }
    osal_kthread_unlock();

    osal_printk("%s start %s\r\n", GATEWAY_MQTT_LOG, g_mqtt_started ? "ok" : "failed");
#else
    osal_printk("%s disabled by Kconfig\r\n", GATEWAY_MQTT_LOG);
#endif
}

void gateway_mqtt_request_reconnect(void)
{
#if CONFIG_GATEWAY_MQTT_ENABLE
    gateway_mqtt_msg_t msg;

    g_reconnect_requested = true;
    if (!g_mqtt_queue_ready) {
        return;
    }
    (void)memset_s(&msg, sizeof(msg), 0, sizeof(msg));
    msg.type = GATEWAY_MQTT_MSG_RECONNECT;
    (void)osal_msg_queue_write_copy(g_mqtt_queue, &msg, sizeof(msg), 0);
#endif
}

void gateway_mqtt_register_command_callback(gateway_mqtt_command_cb_t callback)
{
    g_command_callback = callback;
}

void gateway_mqtt_wait_ready(uint32_t timeout_ms)
{
#if CONFIG_GATEWAY_MQTT_ENABLE
    uint32_t waited = 0;

    while (waited < timeout_ms) {
        if (gateway_mqtt_is_connected()) {
            osal_printk("%s ready after %u ms\r\n", GATEWAY_MQTT_LOG, waited);
            return;
        }
        if (!g_mqtt_started) {
            return;
        }
        osal_msleep(GATEWAY_MQTT_READY_POLL_MS);
        waited += GATEWAY_MQTT_READY_POLL_MS;
    }

    osal_printk("%s ready wait timeout %u ms\r\n", GATEWAY_MQTT_LOG, timeout_ms);
#else
    (void)timeout_ms;
#endif
}

void gateway_mqtt_publish_state(const gateway_ui_state_t *state)
{
#if CONFIG_GATEWAY_MQTT_ENABLE
    gateway_mqtt_msg_t msg;
    int ret;

    if (!g_mqtt_queue_ready || !gateway_mqtt_is_connected() || state == NULL) {
        return;
    }

    (void)memset_s(&msg, sizeof(msg), 0, sizeof(msg));
    msg.type = GATEWAY_MQTT_MSG_REPORT;
    gateway_mqtt_build_state_payload(state, msg.payload, sizeof(msg.payload));
    ret = osal_msg_queue_write_copy(g_mqtt_queue, &msg, sizeof(msg), 0);
    if (ret != OSAL_SUCCESS) {
        osal_printk("%s report drop ret=0x%08X\r\n", GATEWAY_MQTT_LOG, ret);
    }
#else
    (void)state;
#endif
}

bool gateway_mqtt_is_connected(void)
{
    return g_mqtt_connected && gateway_wifi_is_connected();
}

bool gateway_mqtt_has_runtime_config(void)
{
    return gateway_mqtt_has_config();
}

void gateway_mqtt_get_active_config(gateway_runtime_config_t *config)
{
    if (config == NULL) {
        return;
    }
    *config = g_active_config;
}
