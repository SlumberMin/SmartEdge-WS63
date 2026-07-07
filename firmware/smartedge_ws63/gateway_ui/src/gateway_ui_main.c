#include "soc_osal.h"
#include "cmsis_os2.h"
#include <stdio.h>
#include <string.h>
#include "app_init.h"
#include "common_def.h"
#include "errcode.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "lcd_init.h"
#include "gateway_ui.h"
#include "gateway_frame.h"
#include "gateway_config.h"
#include "gateway_latency.h"
#include "gateway_mqtt.h"
#include "gateway_wifi.h"
#include "gateway_webserver.h"
#include "gateway_time.h"
#include "sle_gateway.h"
#include "heart_rate_monitor.h"
#include "ble_gateway_server.h"
#include "tricolor_led.h"
#include "key_driver.h"
#include "buzzer.h"
#include "audio_pwm.h"
#include "audio_voice.h"
#include "gesture_paj7620.h"
#include "gateway_radar_presence.h"
#include "sd_card_probe.h"
#include "sd_storage.h"
#include "sd_fatfs.h"
#include "theme_manager.h"
#include "timer.h"
#include "chip_core_irq.h"
#include "securec.h"

#ifndef CONFIG_GATEWAY_BLE_ENABLE
#define CONFIG_GATEWAY_BLE_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_HEART_RATE_ENABLE
#define CONFIG_GATEWAY_HEART_RATE_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_HTTP_ENABLE
#define CONFIG_GATEWAY_HTTP_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_MQTT_ENABLE
#define CONFIG_GATEWAY_MQTT_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_TIME_SYNC_ENABLE
#define CONFIG_GATEWAY_TIME_SYNC_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_SD_STORAGE_ENABLE
#define CONFIG_GATEWAY_SD_STORAGE_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_SD_FATFS_ENABLE
#define CONFIG_GATEWAY_SD_FATFS_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_SD_THEME_ENABLE
#define CONFIG_GATEWAY_SD_THEME_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
#define CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_AUDIO_VOICE_ENABLE
#define CONFIG_GATEWAY_AUDIO_VOICE_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_RADAR_ENABLE
#define CONFIG_GATEWAY_RADAR_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_RADAR_SCENE_ENABLE
#define CONFIG_GATEWAY_RADAR_SCENE_ENABLE 0
#endif

#ifndef CONFIG_GATEWAY_RADAR_PRESENT_SCENE_ID
#define CONFIG_GATEWAY_RADAR_PRESENT_SCENE_ID 1
#endif

#ifndef CONFIG_GATEWAY_RADAR_EMPTY_SCENE_ID
#define CONFIG_GATEWAY_RADAR_EMPTY_SCENE_ID 2
#endif

#ifndef CONFIG_GATEWAY_RADAR_SCENE_COOLDOWN_MS
#define CONFIG_GATEWAY_RADAR_SCENE_COOLDOWN_MS 20000
#endif
#define GATEWAY_RADAR_SCENE_COOLDOWN_MS ((uint32_t)CONFIG_GATEWAY_RADAR_SCENE_COOLDOWN_MS)

#define LCD_TASK_STACK_SIZE 0x8000  /* 32KB, 原64KB, LVGL峰值~24KB够用 */
#if CONFIG_GATEWAY_MQTT_ENABLE
#define APP_MQTT_UNUSED_ATTR
#else
#define APP_MQTT_UNUSED_ATTR __attribute__((unused))
#endif
#define APP_UNUSED_ATTR __attribute__((unused))

#define LCD_TASK_PRIO 30

#define TIMER_INDEX 1
#define TIMER_PRIORITY 1
#define TICK_US 1000
#define LIGHT_GROUP_ADDR GATEWAY_ADDR_GROUP_LIGHTING
#define APPLIANCE_GROUP_ADDR GATEWAY_ADDR_GROUP_APPLIANCE
#define SECURITY_GROUP_ADDR GATEWAY_ADDR_GROUP_SECURITY
#define APPLIANCE_IR_SLOT_SEND_MARKER 0xF0
#define APPLIANCE_PARAM_IR_LEARN 0x01
#define APPLIANCE_PARAM_RS485_TEST 0x02
#define MQTT_BOOT_WAIT_MS 1000
#define MQTT_CHILD_ACK_WAIT_MS 18000
#define MQTT_CHILD_ACK_POLL_MS 20
#define RADAR_INIT_RETRY_MS 3000
#ifndef CONFIG_GESTURE_POLL_INTERVAL_MS
#define CONFIG_GESTURE_POLL_INTERVAL_MS 180
#endif
#define GESTURE_AUTO_POLL_MS CONFIG_GESTURE_POLL_INTERVAL_MS
#define UI_STATE_MIN_UPDATE_MS 120
#define MQTT_STATE_MIN_REPORT_MS 3000
#define LIGHT_GESTURE_STEP_PERCENT 30U
#define WS2812_EFFECT_STATIC 0U
#define WS2812_EFFECT_RAINBOW 1U
#define WS2812_EFFECT_BREATHE 2U
#define WS2812_EFFECT_CHASE 3U
#define WS2812_EFFECT_FLOW 4U
#define WS2812_EFFECT_SPARKLE 5U

static timer_handle_t timer_handle = NULL;
static uint8_t g_led_color_index = 0;
static char g_last_key_text[64] = "No key event";
static volatile uint8_t g_has_pending_key_event = 0;
static volatile key_id_t g_pending_key_id = KEY_1;
static volatile key_event_type_t g_pending_key_event_type = KEY_EVENT_SHORT_PRESS;
static char g_gateway_status_text[64] = "SLE gateway idle";
static char g_mqtt_command_detail[64] = "idle";
static uint8_t g_envir_node_addr = 0;
static uint16_t g_envir_light_lux = 0;
static uint16_t g_envir_co2_ppm = 0;
static uint16_t g_envir_tvoc_ppb = 0;
static uint16_t g_envir_pm25_ugm3 = 0;
static uint16_t g_envir_pm10_ugm3 = 0;
static uint8_t g_envir_uv_index = 0;
static int32_t g_envir_pressure_pa = 0;
static uint8_t g_envir_battery_percent = 0;
static uint8_t g_light_node_addr = 0;
static uint8_t g_light_brightness_percent = 0;
static uint8_t g_light_cct_percent = 0;
static uint8_t g_light_relay_state = 0;
static bool g_light_rgb_online = false;
static uint8_t g_light_rgb_on = 0;
static uint8_t g_light_rgb_brightness = 80;
static uint8_t g_light_rgb_r = 255;
static uint8_t g_light_rgb_g = 180;
static uint8_t g_light_rgb_b = 80;
static uint8_t g_light_rgb_effect = 0;
static uint8_t g_appliance_node_addr = 0;
static uint8_t g_appliance_relay_mask = 0;
static uint8_t g_appliance_last_local_key = 0;
static uint8_t g_appliance_ir_code_len = 0;
static uint8_t g_appliance_ir_slot_mask = 0;
static uint8_t g_appliance_ir_active_slot = 0;
static bool g_appliance_ir_learning = false;
static uint8_t g_security_node_addr = 0;
static bool g_security_door_open = false;
static bool g_security_water_alarm = false;
static bool g_security_smoke_alarm = false;
static bool g_security_button_alarm = false;
static bool g_security_armed = false;
static bool g_security_alarm_active = false;
static uint8_t g_security_alarm_type = 0;
static uint8_t g_security_alarm_level = 0;
static paj7620_gesture_t g_last_gesture = PAJ7620_GESTURE_NONE;
static bool g_gesture_auto_enabled = false;
static uint32_t g_last_gesture_poll_ms = 0;
static char g_sd_fatfs_ui_text[96] = "SD FatFs idle";
static gateway_ui_state_t g_last_pushed_ui_state;
static char g_last_pushed_status_text[64] = "";
static char g_last_pushed_key_text[64] = "";
static bool g_last_peripheral_valid = false;
static bool g_last_gateway_valid = false;
static bool g_mqtt_command_matched = false;
static volatile bool g_runtime_network_apply_pending = false;
static uint32_t g_last_ui_state_update_ms = 0;
static uint32_t g_last_mqtt_state_report_ms = 0;
static uint32_t g_last_radar_scene_ms = 0;
static uint32_t g_last_radar_init_attempt_ms = 0;
static bool g_voice_wifi_announced = false;
static bool g_voice_mqtt_announced = false;
static bool g_voice_sd_announced = false;
static uint8_t g_key_scene_cursor = 0;

static void app_handle_ui_event(const gateway_ui_event_t *event);
static void app_apply_led_index(void);
static void app_execute_scene(uint8_t scene_id, const char *source);
static void app_voice_for_scene(uint8_t scene_id);
static void app_process_voice_event_hooks(bool wifi_online, bool mqtt_online, bool sd_mounted);
static void app_process_auto_gesture(void);
static void app_process_radar_init(void);
static void app_process_radar_presence(void);
static void APP_UNUSED_ATTR app_send_security_arm(bool armed);
static void APP_UNUSED_ATTR app_send_security_alarm(bool enabled);
#if CONFIG_GATEWAY_BLE_ENABLE
static void ble_gateway_rx_callback(const gateway_frame_t *frame);
#endif

static bool app_ble_is_connected(void)
{
#if CONFIG_GATEWAY_BLE_ENABLE
    return ble_gateway_server_is_connected();
#else
    return false;
#endif
}

static bool app_ble_is_ready(void)
{
#if CONFIG_GATEWAY_BLE_ENABLE
    ble_gateway_server_state_t state;

    ble_gateway_server_get_state(&state);
    return state.ble_ready || state.advertising || state.raw_connected || state.connected;
#else
    return false;
#endif
}

static errcode_t app_ble_notify_frame(const gateway_frame_t *frame)
{
#if CONFIG_GATEWAY_BLE_ENABLE
    return ble_gateway_server_notify_frame(frame);
#else
    unused(frame);
    return ERRCODE_FAIL;
#endif
}

static bool app_wifi_is_connected(void)
{
#if CONFIG_GATEWAY_MQTT_ENABLE || CONFIG_GATEWAY_HTTP_ENABLE
    return gateway_wifi_is_connected();
#else
    return false;
#endif
}

static bool app_mqtt_is_connected(void)
{
#if CONFIG_GATEWAY_MQTT_ENABLE
    return gateway_mqtt_is_connected();
#else
    return false;
#endif
}

static bool app_mqtt_has_runtime_config(void)
{
#if CONFIG_GATEWAY_MQTT_ENABLE
    return gateway_mqtt_has_runtime_config();
#else
    return gateway_config_has_mqtt();
#endif
}

static void APP_UNUSED_ATTR app_request_runtime_network_apply(void)
{
    g_runtime_network_apply_pending = true;
    osal_printk("[gateway] runtime network apply requested\r\n");
}

static void app_process_runtime_network_apply(void)
{
    if (!g_runtime_network_apply_pending) {
        return;
    }
    g_runtime_network_apply_pending = false;

#if CONFIG_GATEWAY_MQTT_ENABLE
    osal_printk("[gateway] runtime network apply: request WiFi/MQTT reconnect\r\n");
    gateway_mqtt_request_reconnect();
    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "BLE: WiFi/MQTT config saved");
#elif CONFIG_GATEWAY_HTTP_ENABLE
    gateway_runtime_config_t config;

    if (!gateway_config_get(&config) || config.wifi_ssid[0] == '\0') {
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "BLE: WiFi config missing");
        osal_printk("[gateway] runtime network apply skipped: no WiFi config\r\n");
        return;
    }
    osal_printk("[gateway] runtime network apply: reconnect WiFi ssid=\"%s\"\r\n", config.wifi_ssid);
    gateway_wifi_disconnect();
    if (gateway_wifi_connect(config.wifi_ssid, config.wifi_psk) == 0) {
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "BLE: WiFi config saved");
        osal_printk("[gateway] runtime network apply: WiFi connected ip=%s\r\n", gateway_wifi_ip_text());
    } else {
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "BLE: WiFi connect failed");
        osal_printk("[gateway] runtime network apply: WiFi connect failed\r\n");
    }
#else
    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "BLE: network disabled");
#endif
}

static void app_hr_get_state(heart_rate_monitor_state_t *state)
{
    if (state == NULL) {
        return;
    }
#if CONFIG_GATEWAY_BLE_ENABLE && CONFIG_GATEWAY_HEART_RATE_ENABLE
    heart_rate_monitor_get_state(state);
#else
    (void)memset_s(state, sizeof(*state), 0, sizeof(*state));
    (void)snprintf(state->device_name, sizeof(state->device_name), "%s", "HR disabled");
#endif
}

static void APP_UNUSED_ATTR app_hr_init(void)
{
#if CONFIG_GATEWAY_BLE_ENABLE && CONFIG_GATEWAY_HEART_RATE_ENABLE
    if (heart_rate_monitor_init() != ERRCODE_SUCC) {
        osal_printk("BLE heart monitor init failed!\r\n");
    }
#endif
}

#if CONFIG_GATEWAY_BLE_ENABLE && CONFIG_GATEWAY_HEART_RATE_ENABLE
static void app_hr_set_active(bool active)
{
    heart_rate_monitor_set_active(active);
}

static void app_hr_process(void)
{
    heart_rate_monitor_process();
}
#endif

static void app_sd_storage_init(void)
{
#if CONFIG_GATEWAY_SD_STORAGE_ENABLE
    (void)sd_storage_init();
#endif
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    (void)sd_fatfs_init();
#endif
#if CONFIG_GATEWAY_SD_THEME_ENABLE
    (void)theme_manager_init();
#endif
}

static bool app_node_addr_is_connected(uint8_t node_addr)
{
    uint8_t i;
    uint8_t count;
    sle_gateway_node_info_t info;

    if (node_addr == 0U) {
        return false;
    }

    count = sle_gateway_get_node_count();
    for (i = 0; i < count; i++) {
        if (sle_gateway_get_node_info(i, &info) && info.connected && info.node_addr == node_addr) {
            return true;
        }
    }

    return false;
}

static bool app_sd_storage_is_available(void)
{
#if CONFIG_GATEWAY_SD_STORAGE_ENABLE
    return sd_storage_is_available();
#else
    return false;
#endif
}

static const char *app_sd_status_text(void)
{
#if CONFIG_GATEWAY_SD_STORAGE_ENABLE
    if (app_sd_storage_is_available()) {
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
        if (sd_fatfs_is_mounted()) {
            return sd_fatfs_status_text();
        }
#endif
        return sd_storage_status_text();
    }
#endif
    return sd_card_status_text();
}

static void app_sd_fatfs_test(void)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    static uint8_t read_buf[64];
    const char *path = "0:/SDTEST.TXT";
    const char *text = "SmartEdge FatFs test\r\n";
    uint32_t read_len = 0;
    uint32_t size = 0;
    errcode_t ret;

    (void)sd_card_probe_once();
    ret = sd_fatfs_mount();
    if (ret == ERRCODE_SUCC) {
        ret = sd_fatfs_write_text(path, text);
    }
    if (ret == ERRCODE_SUCC) {
        ret = sd_fatfs_read_file(path, read_buf, sizeof(read_buf) - 1U, &read_len);
    }
    if (ret == ERRCODE_SUCC) {
        read_buf[read_len] = '\0';
        ret = (memcmp(read_buf, text, strlen(text)) == 0) ? ERRCODE_SUCC : ERRCODE_FAIL;
    }
    (void)sd_fatfs_file_size(path, &size);
    snprintf(g_sd_fatfs_ui_text, sizeof(g_sd_fatfs_ui_text), "SDTEST %s %luB",
        ret == ERRCODE_SUCC ? "OK" : "FAIL",
        (unsigned long)size);
    osal_printk("[sd_fatfs] ui test ret=0x%x size=%lu read=%lu status=\"%s\"\r\n",
        ret,
        (unsigned long)size,
        (unsigned long)read_len,
        sd_fatfs_status_text());
#else
    snprintf(g_sd_fatfs_ui_text, sizeof(g_sd_fatfs_ui_text), "FatFs disabled");
#endif
}

static void app_sd_fatfs_list(void)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    static char list[384];
    char one_line[80];
    uint32_t i;
    errcode_t ret;

    (void)sd_card_probe_once();
    ret = sd_fatfs_mount();
    if (ret == ERRCODE_SUCC) {
        ret = sd_fatfs_list_root(list, sizeof(list));
    }
    if (ret != ERRCODE_SUCC) {
        snprintf(g_sd_fatfs_ui_text, sizeof(g_sd_fatfs_ui_text), "List FAIL: %s", sd_fatfs_status_text());
        osal_printk("[sd_fatfs] ui list fail status=\"%s\"\r\n", sd_fatfs_status_text());
        return;
    }
    for (i = 0; i < sizeof(one_line) - 1U && list[i] != '\0' && list[i] != '\n'; i++) {
        one_line[i] = list[i];
    }
    one_line[i] = '\0';
    snprintf(g_sd_fatfs_ui_text, sizeof(g_sd_fatfs_ui_text), "Root: %s",
        one_line[0] != '\0' ? one_line : "(empty)");
    osal_printk("[sd_fatfs] ui list:\r\n%s\r\n", list[0] != '\0' ? list : "(empty)");
#else
    snprintf(g_sd_fatfs_ui_text, sizeof(g_sd_fatfs_ui_text), "FatFs disabled");
#endif
}

static void app_theme_load_active(void)
{
#if CONFIG_GATEWAY_SD_THEME_ENABLE
    errcode_t ret;

    (void)sd_card_probe_once();
    ret = theme_manager_load_active();
    snprintf(g_sd_fatfs_ui_text, sizeof(g_sd_fatfs_ui_text), "%s", theme_manager_status_text());
    osal_printk("[theme] ui load ret=0x%x status=\"%s\"\r\n", ret, theme_manager_status_text());
    if (ret == ERRCODE_SUCC) {
        (void)audio_voice_play(AUDIO_VOICE_THEME_APPLIED);
    } else {
        (void)audio_voice_play(AUDIO_VOICE_OPERATION_FAIL);
    }
#else
    snprintf(g_sd_fatfs_ui_text, sizeof(g_sd_fatfs_ui_text), "Theme disabled");
#endif
}

typedef struct {
    volatile bool active;
    volatile bool done;
    volatile bool success;
    uint8_t expected_src_addr;
    uint8_t ack_cmd;
    uint8_t status_cmd;
    uint8_t alt_status_cmd;
} mqtt_pending_command_t;

static mqtt_pending_command_t g_mqtt_pending_command;

static void mqtt_set_command_detail(const char *detail)
{
    (void)snprintf(g_mqtt_command_detail, sizeof(g_mqtt_command_detail), "%s",
        (detail != NULL && detail[0] != '\0') ? detail : "unknown");
}

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t on;
} led_demo_color_t;

static const led_demo_color_t g_led_palette[] = {
    {0, 0, 0, 0},
    {80, 0, 0, 1},
    {0, 80, 0, 1},
    {0, 0, 80, 1},
    {50, 50, 50, 1},
    {80, 20, 0, 1},
};

static void TimerCallback(uintptr_t data)
{
    (void)data;
    lv_tick_inc(1);
    uapi_timer_start(timer_handle, TICK_US, TimerCallback, 0);
}

static void app_update_peripheral_ui(void)
{
    tricolor_led_color_t color = tricolor_led_get_color();
    bool rgb_on = tricolor_led_is_on();
    bool buzzer_on = buzzer_is_busy();

    if (g_last_peripheral_valid &&
        g_last_pushed_ui_state.rgb_on == rgb_on &&
        g_last_pushed_ui_state.rgb_r == color.red &&
        g_last_pushed_ui_state.rgb_g == color.green &&
        g_last_pushed_ui_state.rgb_b == color.blue &&
        g_last_pushed_ui_state.buzzer_busy == buzzer_on &&
        strcmp(g_last_pushed_key_text, g_last_key_text) == 0) {
        return;
    }

    gateway_ui_set_peripherals(rgb_on, color.red, color.green, color.blue, buzzer_on, g_last_key_text);
    g_last_pushed_ui_state.rgb_on = rgb_on;
    g_last_pushed_ui_state.rgb_r = color.red;
    g_last_pushed_ui_state.rgb_g = color.green;
    g_last_pushed_ui_state.rgb_b = color.blue;
    g_last_pushed_ui_state.buzzer_busy = buzzer_on;
    snprintf(g_last_pushed_key_text, sizeof(g_last_pushed_key_text), "%s", g_last_key_text);
    g_last_peripheral_valid = true;
}

static void app_update_gateway_ui(void)
{
    gateway_ui_state_t ui_state;
    heart_rate_monitor_state_t hr_state;
    bool same_state;
    bool same_status;
    uint32_t now_ms;
    sle_gateway_state_t gw_state;
    gateway_radar_presence_state_t radar_state = {0};
    bool env_online;
    bool light_online;
    bool appliance_online;
    bool security_online;
    bool wifi_online;
    bool mqtt_online;
    bool sd_mounted;

    gateway_ui_get_state(&ui_state);
    app_hr_get_state(&hr_state);
    gw_state = sle_gateway_get_state();
    env_online = app_node_addr_is_connected(g_envir_node_addr);
    light_online = app_node_addr_is_connected(g_light_node_addr);
    appliance_online = app_node_addr_is_connected(g_appliance_node_addr);
    security_online = app_node_addr_is_connected(g_security_node_addr);
    wifi_online = app_wifi_is_connected();
    mqtt_online = app_mqtt_is_connected();
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    sd_mounted = sd_fatfs_is_mounted();
#else
    sd_mounted = false;
#endif
    app_process_voice_event_hooks(wifi_online, mqtt_online, sd_mounted);
    ui_state.sle_online = (gw_state == SLE_GATEWAY_STATE_CONNECTED) ||
        (gw_state == SLE_GATEWAY_STATE_SCANNING) ||
        (gw_state == SLE_GATEWAY_STATE_CONNECTING) ||
        (gw_state == SLE_GATEWAY_STATE_INITING);
    ui_state.wifi_online = wifi_online;
    ui_state.sync_active = mqtt_online;
    ui_state.online_devices = sle_gateway_get_node_count();
    ui_state.status_text = g_gateway_status_text;
#if CONFIG_GATEWAY_RADAR_ENABLE
    gateway_radar_presence_get_state(&radar_state);
    ui_state.radar_present = radar_state.present;
    ui_state.radar_target_count = radar_state.target_count;
    ui_state.radar_nearest_cm = radar_state.nearest_cm;
#else
    ui_state.radar_present = false;
    ui_state.radar_target_count = 0;
    ui_state.radar_nearest_cm = 0;
#endif
    if (env_online) {
        ui_state.env_light_lux = g_envir_light_lux;
        ui_state.co2_ppm = g_envir_co2_ppm;
        ui_state.tvoc_ppb = g_envir_tvoc_ppb;
        ui_state.pm25_ugm3 = g_envir_pm25_ugm3;
        ui_state.pm10_ugm3 = g_envir_pm10_ugm3;
        ui_state.uv_index = g_envir_uv_index;
        ui_state.pressure_pa = g_envir_pressure_pa;
        ui_state.battery_percent = g_envir_battery_percent == 0 ? ui_state.battery_percent : g_envir_battery_percent;
    }
    ui_state.env_online = env_online;
    ui_state.light_brightness = g_light_brightness_percent;
    ui_state.light_cct_percent = g_light_cct_percent;
    ui_state.light_on = light_online && (g_light_relay_state != 0);
    ui_state.light_online = light_online;
    ui_state.light_rgb_online = light_online && g_light_rgb_online;
    ui_state.light_rgb_on = light_online && (g_light_rgb_on != 0);
    ui_state.light_rgb_brightness = g_light_rgb_brightness;
    ui_state.light_rgb_r = g_light_rgb_r;
    ui_state.light_rgb_g = g_light_rgb_g;
    ui_state.light_rgb_b = g_light_rgb_b;
    ui_state.light_rgb_effect = g_light_rgb_effect;
    ui_state.appliance_online = appliance_online;
    ui_state.appliance_ir_learning = g_appliance_ir_learning;
    ui_state.appliance_node_addr = appliance_online ? g_appliance_node_addr : 0U;
    ui_state.appliance_relay_mask = appliance_online ? g_appliance_relay_mask : 0U;
    ui_state.appliance_last_local_key = g_appliance_last_local_key;
    ui_state.appliance_ir_code_len = g_appliance_ir_code_len;
    ui_state.appliance_ir_slot_mask = g_appliance_ir_slot_mask;
    ui_state.appliance_ir_active_slot = g_appliance_ir_active_slot;
    ui_state.security_online = security_online;
    ui_state.security_node_addr = security_online ? g_security_node_addr : 0U;
    ui_state.security_door_open = security_online && g_security_door_open;
    ui_state.security_water_alarm = security_online && g_security_water_alarm;
    ui_state.security_smoke_alarm = security_online && g_security_smoke_alarm;
    ui_state.security_button_alarm = security_online && g_security_button_alarm;
    ui_state.security_armed = g_security_armed;
    ui_state.security_alarm_active = security_online && g_security_alarm_active;
    ui_state.security_alarm_type = security_online ? g_security_alarm_type : 0U;
    ui_state.security_alarm_level = security_online ? g_security_alarm_level : 0U;
    ui_state.heart_rate_bpm = hr_state.heart_rate_bpm;
    ui_state.heart_rate_rssi = hr_state.rssi;
    ui_state.heart_rate_online = hr_state.has_measurement;
    ui_state.sd_present = sd_card_is_present();
    ui_state.sd_ready = sd_card_is_ready();
    ui_state.sd_storage_ready = app_sd_storage_is_available();
    ui_state.sd_status_text = g_sd_fatfs_ui_text[0] != '\0' ? g_sd_fatfs_ui_text : app_sd_status_text();
    ui_state.gesture_ready = paj7620_is_ready();
    ui_state.gesture_last = (uint8_t)g_last_gesture;
    ui_state.gesture_status_text = paj7620_status_text();
    ui_state.audio_pwm_ready = audio_pwm_is_ready();
    ui_state.audio_pwm_active = audio_pwm_is_active() || audio_voice_is_active();
    ui_state.audio_status_text = audio_voice_is_ready() ? audio_voice_status_text() : audio_pwm_status_text();
    ui_state.mqtt_configured = app_mqtt_has_runtime_config();
    ui_state.ble_ready = app_ble_is_ready();
    ui_state.ble_connected = app_ble_is_connected();
    ui_state.gesture_auto_enabled = g_gesture_auto_enabled;
    ui_state.heart_rate_enabled = (CONFIG_GATEWAY_BLE_ENABLE && CONFIG_GATEWAY_HEART_RATE_ENABLE);
    ui_state.http_enabled = CONFIG_GATEWAY_HTTP_ENABLE;
    ui_state.peripheral_test_enabled = CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE;
    ui_state.wifi_ssid_text = gateway_config_wifi_ssid_text();
    ui_state.wifi_ip_text = gateway_wifi_ip_text();
    ui_state.mqtt_broker_text = gateway_config_mqtt_broker_text();

    same_state = g_last_gateway_valid &&
        memcmp(&g_last_pushed_ui_state, &ui_state, sizeof(ui_state)) == 0;
    same_status = g_last_gateway_valid &&
        strcmp(g_last_pushed_status_text, g_gateway_status_text) == 0;

    if (same_state && same_status) {
        return;
    }

    now_ms = lv_tick_get();
    if (!g_last_gateway_valid || same_status ||
        (now_ms - g_last_ui_state_update_ms) >= UI_STATE_MIN_UPDATE_MS) {
        gateway_ui_set_state(&ui_state);
        snprintf(g_last_pushed_status_text, sizeof(g_last_pushed_status_text), "%s", g_gateway_status_text);
        g_last_pushed_ui_state = ui_state;
        g_last_gateway_valid = true;
        g_last_ui_state_update_ms = now_ms;
    }

    if (!same_state && (now_ms - g_last_mqtt_state_report_ms) >= MQTT_STATE_MIN_REPORT_MS) {
#if CONFIG_GATEWAY_MQTT_ENABLE
        gateway_mqtt_publish_state(&ui_state);
#endif
        g_last_mqtt_state_report_ms = now_ms;
    }
}

#if CONFIG_GATEWAY_BLE_ENABLE && CONFIG_GATEWAY_HEART_RATE_ENABLE
static void app_update_heart_rate_page_state(void)
{
    app_hr_set_active(gateway_ui_get_current_page() == GATEWAY_PAGE_HEART_RATE);
}
#endif

#if CONFIG_GATEWAY_BLE_ENABLE
static void app_notify_gateway_config_ack(uint8_t status, uint8_t seq, bool applied)
{
    gateway_frame_t ack;

    (void)memset_s(&ack, sizeof(ack), 0, sizeof(ack));
    ack.src_addr = GATEWAY_ADDR_GATEWAY;
    ack.dst_addr = GATEWAY_ADDR_GATEWAY;
    ack.cmd = GATEWAY_CMD_GATEWAY_CONFIG_ACK;
    ack.payload_len = 3;
    ack.payload[0] = status;
    ack.payload[1] = seq;
    ack.payload[2] = applied ? 1U : 0U;
    (void)app_ble_notify_frame(&ack);
}

static void app_notify_gateway_status(void)
{
    gateway_frame_t reply;

    (void)memset_s(&reply, sizeof(reply), 0, sizeof(reply));
    reply.src_addr = GATEWAY_ADDR_GATEWAY;
    reply.dst_addr = GATEWAY_ADDR_GATEWAY;
    reply.cmd = GATEWAY_CMD_GATEWAY_STATUS_REPLY;
    reply.payload_len = gateway_config_build_status_payload_ex(reply.payload, sizeof(reply.payload),
        app_wifi_is_connected(), app_mqtt_is_connected(), app_ble_is_connected(),
        g_gesture_auto_enabled, sd_card_is_ready(), g_last_pushed_ui_state.heart_rate_bpm,
        g_last_pushed_ui_state.heart_rate_rssi, g_last_pushed_ui_state.heart_rate_online,
        gateway_wifi_ip_text());
    (void)app_ble_notify_frame(&reply);
}

static void app_handle_gateway_config_frame(const gateway_frame_t *frame)
{
    bool applied = false;
    uint8_t status;

    if (frame == NULL) {
        return;
    }
    status = gateway_config_handle_fragment(frame->payload, frame->payload_len, &applied);
    if (applied) {
        app_request_runtime_network_apply();
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "BLE: config saved");
    } else if (status == GATEWAY_CONFIG_ACK_OK) {
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "BLE: config fragment %u",
            frame->payload_len > 0 ? (unsigned)(frame->payload[0] + 1U) : 0U);
    } else {
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "BLE: config failed %u", status);
    }
    app_notify_gateway_config_ack(status, frame->payload_len > 0 ? frame->payload[0] : 0U, applied);
    if (applied) {
        (void)audio_voice_play(AUDIO_VOICE_PROVISION_OK);
        app_notify_gateway_status();
    }
}

static void app_dispatch_gateway_frame(const gateway_frame_t *frame)
{
    if (frame == NULL) {
        return;
    }

    switch (frame->cmd) {
        case GATEWAY_CMD_GATEWAY_CONFIG:
            app_handle_gateway_config_frame(frame);
            break;
        case GATEWAY_CMD_GATEWAY_STATUS_QUERY:
            app_notify_gateway_status();
            break;
        case GATEWAY_CMD_SECURITY_ARM:
            app_send_security_arm(frame->payload_len > 0 && frame->payload[0] != 0);
            break;
        case GATEWAY_CMD_SYNC_ALARM:
            app_send_security_alarm(frame->payload_len > 0 && frame->payload[0] != 0);
            break;
        case GATEWAY_CMD_LIGHT_ON:
        case GATEWAY_CMD_LIGHT_OFF:
        case GATEWAY_CMD_LIGHT_BRIGHTNESS:
        case GATEWAY_CMD_LIGHT_CCT:
        case GATEWAY_CMD_WS2812_CTRL:
        case GATEWAY_CMD_SYNC_LIGHT_GROUP:
        case GATEWAY_CMD_SCENE_EXEC:
        case GATEWAY_CMD_SENSOR_READ:
        case GATEWAY_CMD_RELAY_CTRL:
        case GATEWAY_CMD_IR_SEND:
        case GATEWAY_CMD_PARAM_CONFIG:
            {
                gateway_frame_t tx_frame = *frame;
                tx_frame.src_addr = GATEWAY_ADDR_GATEWAY;
                (void)sle_gateway_send_frame_ex(&tx_frame);
            }
            break;
        default:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
                "BLE app cmd 0x%02X ignored", frame->cmd);
            break;
    }
}
#endif

static uint16_t app_read_u16_be(const uint8_t *data)
{
    if (data == NULL) {
        return 0;
    }

    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static void app_handle_envir_frame(const gateway_frame_t *frame)
{
    int16_t temp_tenths;
    uint16_t hum_tenths;
    uint16_t light_lux;

    if (frame == NULL || frame->payload_len < 6) {
        return;
    }

    temp_tenths = (int16_t)app_read_u16_be(&frame->payload[0]);
    hum_tenths = app_read_u16_be(&frame->payload[2]);
    light_lux = app_read_u16_be(&frame->payload[4]);
    g_envir_node_addr = frame->src_addr;
    g_envir_light_lux = light_lux;
    g_envir_co2_ppm = 0;
    g_envir_tvoc_ppb = 0;

    gateway_ui_set_environment((uint16_t)temp_tenths, hum_tenths, light_lux, g_envir_co2_ppm, g_envir_tvoc_ppb);
    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
        "Env node %u: %d.%dC %u.%u%% %ulx",
        frame->src_addr,
        temp_tenths / 10,
        temp_tenths >= 0 ? (temp_tenths % 10) : -(temp_tenths % 10),
        hum_tenths / 10,
        hum_tenths % 10,
        light_lux);
}

static void app_handle_light_state_frame(const gateway_frame_t *frame)
{
    if (frame == NULL || frame->payload_len < 3) {
        return;
    }

    g_light_node_addr = frame->src_addr;
    g_light_relay_state = frame->payload[0];
    g_light_brightness_percent = frame->payload[1];
    g_light_cct_percent = frame->payload[2];
    g_light_rgb_online = (frame->payload_len >= 9);
    if (frame->payload_len >= 9) {
        g_light_rgb_on = frame->payload[3];
        g_light_rgb_brightness = frame->payload[4];
        g_light_rgb_r = frame->payload[5];
        g_light_rgb_g = frame->payload[6];
        g_light_rgb_b = frame->payload[7];
        g_light_rgb_effect = frame->payload[8];
    }

    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
        "Light node %u: %s %u%% CCT %u%% RGB %s",
        frame->src_addr,
        g_light_relay_state ? "ON" : "OFF",
        g_light_brightness_percent,
        g_light_cct_percent,
        (g_light_rgb_online && g_light_rgb_on) ? "ON" : "OFF");
}

static void app_handle_appliance_state_frame(const gateway_frame_t *frame)
{
    if (frame == NULL || frame->payload_len < 4) {
        return;
    }

    g_appliance_node_addr = frame->src_addr;
    g_appliance_relay_mask = frame->payload[0];
    g_appliance_last_local_key = frame->payload[1];
    g_appliance_ir_code_len = frame->payload[2];
    g_appliance_ir_slot_mask = frame->payload[3];
    if (g_appliance_ir_code_len > 0 || g_appliance_ir_slot_mask != 0) {
        g_appliance_ir_learning = false;
    }

    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
        "Home node %u: relay=0x%02X key=%u ir=%uB slots=0x%02X",
        frame->src_addr,
        g_appliance_relay_mask,
        g_appliance_last_local_key,
        g_appliance_ir_code_len,
        g_appliance_ir_slot_mask);
}

static void app_handle_security_state_frame(const gateway_frame_t *frame)
{
    if (frame == NULL || frame->payload_len < 6) {
        return;
    }

    g_security_node_addr = frame->src_addr;
    g_security_door_open = (frame->payload[0] != 0);
    g_security_water_alarm = (frame->payload[1] != 0);
    g_security_smoke_alarm = (frame->payload[2] != 0);
    g_security_button_alarm = (frame->payload[3] != 0);
    g_security_armed = (frame->payload[4] != 0);
    g_security_alarm_active = (frame->payload[5] != 0);

    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
        "Security %u: door=%u water=%u smoke=%u button=%u alarm=%u",
        frame->src_addr,
        g_security_door_open ? 1U : 0U,
        g_security_water_alarm ? 1U : 0U,
        g_security_smoke_alarm ? 1U : 0U,
        g_security_button_alarm ? 1U : 0U,
        g_security_alarm_active ? 1U : 0U);
}

static void app_handle_alarm_report_frame(const gateway_frame_t *frame)
{
    if (frame == NULL || frame->payload_len < 2) {
        return;
    }

    g_security_node_addr = frame->src_addr;
    g_security_alarm_type = frame->payload[0];
    g_security_alarm_level = frame->payload[1];
    g_security_alarm_active = (g_security_alarm_type != 0);
    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
        "Security alarm type=%u level=%u", g_security_alarm_type, g_security_alarm_level);
}

static void APP_UNUSED_ATTR app_send_security_arm(bool armed)
{
    uint8_t payload = armed ? 1U : 0U;
    errcode_t ret = sle_gateway_send_frame(SECURITY_GROUP_ADDR, GATEWAY_CMD_SECURITY_ARM, &payload, 1);

    g_security_armed = armed;
    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
        "Security arm %s ret=%d", armed ? "ON" : "OFF", ret);
}

static void APP_UNUSED_ATTR app_send_security_alarm(bool enabled)
{
    uint8_t payload = enabled ? 1U : 0U;
    errcode_t ret = sle_gateway_send_frame(SECURITY_GROUP_ADDR, GATEWAY_CMD_SYNC_ALARM, &payload, 1);

    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
        "Security alarm sync %s ret=%d", enabled ? "ON" : "OFF", ret);
}

static void mqtt_pending_begin(uint8_t expected_src_addr, uint8_t ack_cmd, uint8_t status_cmd)
{
    mqtt_set_command_detail("accepted_waiting_node");
    g_mqtt_pending_command.alt_status_cmd = 0U;
    g_mqtt_pending_command.expected_src_addr = expected_src_addr;
    g_mqtt_pending_command.ack_cmd = ack_cmd;
    g_mqtt_pending_command.status_cmd = status_cmd;
    g_mqtt_pending_command.success = false;
    g_mqtt_pending_command.done = false;
    g_mqtt_pending_command.active = true;
}

static void mqtt_pending_begin_any_status(uint8_t expected_src_addr, uint8_t status_cmd, uint8_t alt_status_cmd)
{
    mqtt_set_command_detail("accepted_waiting_node");
    g_mqtt_pending_command.expected_src_addr = expected_src_addr;
    g_mqtt_pending_command.ack_cmd = 0U;
    g_mqtt_pending_command.status_cmd = status_cmd;
    g_mqtt_pending_command.alt_status_cmd = alt_status_cmd;
    g_mqtt_pending_command.success = false;
    g_mqtt_pending_command.done = false;
    g_mqtt_pending_command.active = true;
}

static void mqtt_pending_finish(bool success)
{
    if (!g_mqtt_pending_command.active || g_mqtt_pending_command.done) {
        return;
    }

    g_mqtt_pending_command.success = success;
    g_mqtt_pending_command.done = true;
}

static bool mqtt_pending_wait(void)
{
    uint32_t waited = 0;
    uint32_t start_ms = gateway_latency_now_ms();
    bool success;

    if (!g_mqtt_pending_command.active) {
        return true;
    }

    while (!g_mqtt_pending_command.done && waited < MQTT_CHILD_ACK_WAIT_MS) {
        osal_msleep(MQTT_CHILD_ACK_POLL_MS);
        waited += MQTT_CHILD_ACK_POLL_MS;
    }

    success = g_mqtt_pending_command.done && g_mqtt_pending_command.success;
    if (!g_mqtt_pending_command.done) {
        mqtt_set_command_detail("node_timeout");
        osal_printk("[gateway] mqtt child ack timeout ack=0x%02X status=0x%02X\r\n",
            g_mqtt_pending_command.ack_cmd, g_mqtt_pending_command.status_cmd);
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "MQTT: child ack timeout");
    } else {
        mqtt_set_command_detail(success ? "node_success" : "node_failed");
    }
    gateway_latency_trace("mqtt", "child_ack", start_ms, g_mqtt_command_detail);
    g_mqtt_pending_command.active = false;
    g_mqtt_pending_command.done = false;
    g_mqtt_pending_command.success = false;
    return success;
}

static void mqtt_pending_handle_frame(const gateway_frame_t *frame)
{
    bool src_match;

    if (frame == NULL || !g_mqtt_pending_command.active || g_mqtt_pending_command.done) {
        return;
    }

    src_match = (g_mqtt_pending_command.expected_src_addr == 0U) ||
        (frame->src_addr == g_mqtt_pending_command.expected_src_addr);
    if (!src_match) {
        return;
    }

    if (frame->cmd == GATEWAY_CMD_COMMON_ACK && frame->payload_len >= 2 &&
        frame->payload[0] == g_mqtt_pending_command.ack_cmd) {
        mqtt_pending_finish(frame->payload[1] == 0U);
        return;
    }

    if ((g_mqtt_pending_command.status_cmd != 0U && frame->cmd == g_mqtt_pending_command.status_cmd) ||
        (g_mqtt_pending_command.alt_status_cmd != 0U && frame->cmd == g_mqtt_pending_command.alt_status_cmd)) {
        mqtt_pending_finish(true);
    }
}

static void app_send_light_group(uint8_t brightness, uint8_t cct)
{
    uint8_t payload[2];

    payload[0] = brightness;
    payload[1] = cct;
    (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_SYNC_LIGHT_GROUP, payload, sizeof(payload));
}

static void app_send_light_rgb(void)
{
    uint8_t payload[6];

    payload[0] = g_light_rgb_on;
    payload[1] = g_light_rgb_brightness;
    payload[2] = g_light_rgb_r;
    payload[3] = g_light_rgb_g;
    payload[4] = g_light_rgb_b;
    payload[5] = g_light_rgb_effect;
    (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_WS2812_CTRL, payload, sizeof(payload));
}

static void app_apply_light_rgb_palette(uint8_t index)
{
    static const uint8_t palette[][3] = {
        {255, 181, 90},
        {255, 59, 48},
        {255, 138, 0},
        {255, 214, 10},
        {48, 209, 88},
        {0, 199, 190},
        {100, 210, 255},
        {10, 132, 255},
        {94, 92, 230},
        {191, 90, 242},
        {255, 45, 85},
        {255, 255, 255},
    };
    uint8_t color_index = index;

    if (color_index >= (sizeof(palette) / sizeof(palette[0]))) {
        color_index = 0;
    }

    g_light_rgb_on = 1;
    g_light_rgb_r = palette[color_index][0];
    g_light_rgb_g = palette[color_index][1];
    g_light_rgb_b = palette[color_index][2];
    g_light_rgb_effect = WS2812_EFFECT_STATIC;
    app_send_light_rgb();
}

static void app_apply_light_rgb_custom(uint8_t r, uint8_t g, uint8_t b)
{
    g_light_rgb_on = 1;
    g_light_rgb_r = r;
    g_light_rgb_g = g;
    g_light_rgb_b = b;
    g_light_rgb_effect = WS2812_EFFECT_STATIC;
    app_send_light_rgb();
}

static void app_apply_light_rgb_effect(uint8_t effect)
{
    if (effect > WS2812_EFFECT_SPARKLE) {
        effect = WS2812_EFFECT_STATIC;
    }
    g_light_rgb_on = 1;
    g_light_rgb_effect = effect;
    app_send_light_rgb();
}

static void app_query_appliance_node(void)
{
    (void)sle_gateway_send_frame(APPLIANCE_GROUP_ADDR, GATEWAY_CMD_SENSOR_READ, NULL, 0);
}

static void app_send_appliance_relay(uint8_t relay_index, bool on)
{
    uint8_t payload[2];

    payload[0] = (uint8_t)(relay_index + 1U);
    payload[1] = on ? 1U : 0U;
    (void)sle_gateway_send_frame(APPLIANCE_GROUP_ADDR, GATEWAY_CMD_RELAY_CTRL, payload, sizeof(payload));
}

static void app_toggle_appliance_relay(uint8_t relay_index)
{
    bool on;

    on = ((g_appliance_relay_mask & (1U << relay_index)) == 0);
    app_send_appliance_relay(relay_index, on);
}

static void app_start_appliance_ir_learn(uint8_t slot)
{
    uint8_t payload[2] = { APPLIANCE_PARAM_IR_LEARN, slot };

    g_appliance_ir_active_slot = slot;
    g_appliance_ir_learning = true;
    (void)sle_gateway_send_frame(APPLIANCE_GROUP_ADDR, GATEWAY_CMD_PARAM_CONFIG, payload, sizeof(payload));
#if CONFIG_GATEWAY_SD_STORAGE_ENABLE
    (void)sd_storage_append(SD_STORAGE_FILE_IR_SLOTS, payload, sizeof(payload));
#endif
}

static void app_send_appliance_rs485_test(void)
{
    uint8_t payload = APPLIANCE_PARAM_RS485_TEST;

    (void)sle_gateway_send_frame(APPLIANCE_GROUP_ADDR, GATEWAY_CMD_PARAM_CONFIG, &payload, 1);
}

static void app_send_appliance_ir_slot(uint8_t slot)
{
    uint8_t payload[2] = { APPLIANCE_IR_SLOT_SEND_MARKER, slot };

    g_appliance_ir_active_slot = slot;
    (void)sle_gateway_send_frame(APPLIANCE_GROUP_ADDR, GATEWAY_CMD_IR_SEND, payload, sizeof(payload));
}

static const char *app_scene_name(uint8_t scene_id)
{
    switch (scene_id) {
        case 1:
            return "Home";
        case 2:
            return "Away";
        case 3:
            return "Sleep";
        case 4:
            return "Movie";
        default:
            return "Custom";
    }
}

static void app_voice_for_scene(uint8_t scene_id)
{
#if CONFIG_GATEWAY_AUDIO_VOICE_ENABLE
    switch (scene_id) {
        case 1:
            (void)audio_voice_play(AUDIO_VOICE_SCENE_HOME);
            break;
        case 2:
            (void)audio_voice_play(AUDIO_VOICE_SCENE_AWAY);
            break;
        case 3:
            (void)audio_voice_play(AUDIO_VOICE_SCENE_SLEEP);
            break;
        case 4:
            (void)audio_voice_play(AUDIO_VOICE_SCENE_MOVIE);
            break;
        default:
            break;
    }
#else
    (void)scene_id;
#endif
}

static void app_process_voice_event_hooks(bool wifi_online, bool mqtt_online, bool sd_mounted)
{
#if CONFIG_GATEWAY_AUDIO_VOICE_ENABLE
    if (wifi_online && !g_voice_wifi_announced) {
        g_voice_wifi_announced = true;
        (void)audio_voice_play(AUDIO_VOICE_WIFI_CONNECTED);
    } else if (!wifi_online) {
        g_voice_wifi_announced = false;
        g_voice_mqtt_announced = false;
    }

    if (mqtt_online && !g_voice_mqtt_announced) {
        g_voice_mqtt_announced = true;
        (void)audio_voice_play(AUDIO_VOICE_MQTT_ONLINE);
    } else if (!mqtt_online) {
        g_voice_mqtt_announced = false;
    }

    if (sd_mounted && !g_voice_sd_announced) {
        g_voice_sd_announced = true;
        (void)audio_voice_play(AUDIO_VOICE_SD_READY);
    } else if (!sd_mounted) {
        g_voice_sd_announced = false;
    }
#else
    unused(wifi_online);
    unused(mqtt_online);
    unused(sd_mounted);
#endif
}

static void app_execute_scene(uint8_t scene_id, const char *source)
{
    uint8_t light_payload = 0xFF;

    switch (scene_id) {
        case 1:
            g_light_relay_state = 1;
            g_light_brightness_percent = 80;
            g_light_cct_percent = 65;
            g_light_rgb_on = 1;
            g_light_rgb_brightness = 75;
            g_light_rgb_r = 255;
            g_light_rgb_g = 180;
            g_light_rgb_b = 80;
            g_light_rgb_effect = WS2812_EFFECT_STATIC;
            (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_ON, &light_payload, 1);
            app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
            app_send_light_rgb();
            break;
        case 2:
            g_light_relay_state = 0;
            g_light_rgb_on = 0;
            (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_OFF, NULL, 0);
            app_send_light_rgb();
            for (uint8_t i = 0; i < 4U; i++) {
                app_send_appliance_relay(i, false);
            }
            g_appliance_relay_mask = 0;
            break;
        case 3:
            g_light_relay_state = 1;
            g_light_brightness_percent = 15;
            g_light_cct_percent = 85;
            g_light_rgb_on = 1;
            g_light_rgb_brightness = 18;
            g_light_rgb_r = 255;
            g_light_rgb_g = 96;
            g_light_rgb_b = 32;
            g_light_rgb_effect = WS2812_EFFECT_STATIC;
            (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_ON, &light_payload, 1);
            app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
            app_send_light_rgb();
            break;
        case 4:
            g_light_relay_state = 1;
            g_light_brightness_percent = 35;
            g_light_cct_percent = 25;
            g_light_rgb_on = 1;
            g_light_rgb_brightness = 70;
            g_light_rgb_r = 80;
            g_light_rgb_g = 60;
            g_light_rgb_b = 255;
            g_light_rgb_effect = WS2812_EFFECT_FLOW;
            (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_ON, &light_payload, 1);
            app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
            app_send_light_rgb();
            break;
        default:
            break;
    }

    app_voice_for_scene(scene_id);
    gateway_ui_set_scene_name(app_scene_name(scene_id));
    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "%s scene: %s",
        source != NULL ? source : "UI", app_scene_name(scene_id));
#if CONFIG_GATEWAY_SD_STORAGE_ENABLE
    {
        char scene_record[48];
        int len = snprintf(scene_record, sizeof(scene_record), "{\"scene\":%u,\"source\":\"%s\"}\n",
            scene_id, source != NULL ? source : "UI");
        if (len > 0) {
            (void)sd_storage_write(SD_STORAGE_FILE_SCENE_BACKUP,
                (const uint8_t *)scene_record, (uint16_t)len);
        }
    }
#endif
    osal_printk("[gateway] scene %u from %s\r\n", scene_id, source != NULL ? source : "unknown");
}

static void app_apply_gesture_action(paj7620_gesture_t gesture, const char *source)
{
    if (gesture == PAJ7620_GESTURE_NONE) {
        return;
    }

    g_last_gesture = gesture;
    if (gesture == PAJ7620_GESTURE_UP && g_light_brightness_percent < 100U) {
        g_light_brightness_percent = (uint8_t)((g_light_brightness_percent + LIGHT_GESTURE_STEP_PERCENT) > 100U ?
            100U : (g_light_brightness_percent + LIGHT_GESTURE_STEP_PERCENT));
        app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
    } else if (gesture == PAJ7620_GESTURE_DOWN && g_light_brightness_percent > 0U) {
        g_light_brightness_percent = g_light_brightness_percent > LIGHT_GESTURE_STEP_PERCENT ?
            (uint8_t)(g_light_brightness_percent - LIGHT_GESTURE_STEP_PERCENT) : 0U;
        app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
    } else if (gesture == PAJ7620_GESTURE_RIGHT && g_light_cct_percent < 100U) {
        g_light_cct_percent = (uint8_t)((g_light_cct_percent + LIGHT_GESTURE_STEP_PERCENT) > 100U ?
            100U : (g_light_cct_percent + LIGHT_GESTURE_STEP_PERCENT));
        app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
    } else if (gesture == PAJ7620_GESTURE_LEFT && g_light_cct_percent > 0U) {
        g_light_cct_percent = g_light_cct_percent > LIGHT_GESTURE_STEP_PERCENT ?
            (uint8_t)(g_light_cct_percent - LIGHT_GESTURE_STEP_PERCENT) : 0U;
        app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
    } else if (gesture == PAJ7620_GESTURE_FORWARD || gesture == PAJ7620_GESTURE_WAVE) {
        app_execute_scene(1, source);
    } else if (gesture == PAJ7620_GESTURE_BACKWARD) {
        app_execute_scene(2, source);
    } else if (gesture == PAJ7620_GESTURE_CLOCKWISE) {
        app_execute_scene(4, source);
    } else if (gesture == PAJ7620_GESTURE_COUNTER_CLOCKWISE) {
        app_execute_scene(3, source);
    }

    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "%s gesture %s",
        source != NULL ? source : "UI", paj7620_gesture_name(gesture));
    osal_printk("[gateway] gesture %s from %s\r\n",
        paj7620_gesture_name(gesture), source != NULL ? source : "unknown");
}

static void app_process_auto_gesture(void)
{
    uint32_t now;
    uint32_t start_ms;
    paj7620_gesture_t gesture = PAJ7620_GESTURE_NONE;

    if (!g_gesture_auto_enabled) {
        return;
    }
    now = (uint32_t)osal_get_jiffies();
    if ((uint32_t)(now - g_last_gesture_poll_ms) < GESTURE_AUTO_POLL_MS) {
        return;
    }
    g_last_gesture_poll_ms = now;

    start_ms = gateway_latency_now_ms();
    if (paj7620_read_gesture(&gesture) == ERRCODE_SUCC && gesture != PAJ7620_GESTURE_NONE) {
        app_apply_gesture_action(gesture, "Auto");
        gateway_latency_trace("paj", paj7620_gesture_name(gesture), start_ms, "triggered");
    }
}

static void app_process_radar_presence(void)
{
#if CONFIG_GATEWAY_RADAR_ENABLE
    uint32_t start_ms = gateway_latency_now_ms();
    bool present = false;
    gateway_radar_presence_state_t radar_state;

    if (!gateway_radar_presence_consume_changed(&present)) {
        return;
    }

    gateway_radar_presence_get_state(&radar_state);
    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
        "Radar: %s targets=%u range=%dcm",
        present ? "presence" : "empty",
        radar_state.target_count,
        radar_state.nearest_cm);
    osal_printk("[gateway][radar] presence=%u targets=%u range=%dcm vel=%dcm/s\r\n",
        present ? 1U : 0U,
        radar_state.target_count,
        radar_state.nearest_cm,
        radar_state.nearest_velocity_cms);

#if CONFIG_GATEWAY_RADAR_SCENE_ENABLE
    uint8_t scene_id = present ? CONFIG_GATEWAY_RADAR_PRESENT_SCENE_ID : CONFIG_GATEWAY_RADAR_EMPTY_SCENE_ID;
    if (scene_id != 0U) {
        uint32_t now_ms = gateway_latency_now_ms();
        if (GATEWAY_RADAR_SCENE_COOLDOWN_MS == 0U ||
            g_last_radar_scene_ms == 0 ||
            (uint32_t)(now_ms - g_last_radar_scene_ms) >= GATEWAY_RADAR_SCENE_COOLDOWN_MS) {
            g_last_radar_scene_ms = now_ms;
            app_execute_scene(scene_id, "Radar");
        } else {
            osal_printk("[gateway][radar] scene cooldown skip scene=%u remain=%lums\r\n",
                scene_id,
                (unsigned long)(GATEWAY_RADAR_SCENE_COOLDOWN_MS - (now_ms - g_last_radar_scene_ms)));
        }
    }
#endif
    gateway_latency_trace("radar", present ? "presence" : "empty", start_ms, "changed");
#endif
}

static void app_process_radar_init(void)
{
#if CONFIG_GATEWAY_RADAR_ENABLE
    uint32_t now_ms;

    if (gateway_radar_presence_is_ready()) {
        return;
    }

    now_ms = gateway_latency_now_ms();
    if (g_last_radar_init_attempt_ms != 0U &&
        (uint32_t)(now_ms - g_last_radar_init_attempt_ms) < RADAR_INIT_RETRY_MS) {
        return;
    }

    g_last_radar_init_attempt_ms = now_ms;
    if (gateway_radar_presence_init() != ERRCODE_SUCC) {
        osal_printk("[gateway][radar] init deferred, retry in %ums\r\n", RADAR_INIT_RETRY_MS);
    }
#endif
}

static void app_handle_ui_event(const gateway_ui_event_t *event)
{
    uint8_t payload;

    if (event == NULL) {
        return;
    }

    switch (event->type) {
        case GATEWAY_UI_EVENT_LIGHT_POWER:
            if (event->index != 0U) {
                break;
            }
            payload = 0xFF;
            if (event->on) {
                g_light_relay_state = 1;
                (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_ON, &payload, 1);
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: light ON");
            } else {
                g_light_relay_state = 0;
                (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_OFF, &payload, 1);
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: light OFF");
            }
            break;
        case GATEWAY_UI_EVENT_LIGHT_BRIGHTNESS:
            g_light_brightness_percent = (uint8_t)event->value;
            app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: brightness %u%%", g_light_brightness_percent);
            break;
        case GATEWAY_UI_EVENT_LIGHT_CCT:
            g_light_cct_percent = (uint8_t)event->value;
            app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: CCT %u%%", g_light_cct_percent);
            break;
        case GATEWAY_UI_EVENT_RELAY_TOGGLE:
            app_send_appliance_relay(event->index, event->on);
            if (event->on) {
                g_appliance_relay_mask |= (uint8_t)(1U << event->index);
            } else {
                g_appliance_relay_mask &= (uint8_t)~(1U << event->index);
            }
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: relay %u %s",
                (unsigned)(event->index + 1U), event->on ? "ON" : "OFF");
            break;
        case GATEWAY_UI_EVENT_IR_START_LEARN:
            app_start_appliance_ir_learn(event->index);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: IR learn slot %u",
                (unsigned)(event->index + 1U));
            break;
        case GATEWAY_UI_EVENT_IR_SEND_DEMO:
            app_send_appliance_ir_slot(event->index);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: IR send slot %u",
                (unsigned)(event->index + 1U));
            break;
        case GATEWAY_UI_EVENT_RS485_TEST:
            app_send_appliance_rs485_test();
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: RS485 test");
            break;
        case GATEWAY_UI_EVENT_NODE_RGB_TOGGLE:
            g_light_rgb_on = event->on ? 1U : 0U;
            app_send_light_rgb();
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: WS2812 %s",
                event->on ? "ON" : "OFF");
            break;
        case GATEWAY_UI_EVENT_NODE_RGB_COLOR:
            if (event->value <= 100U) {
                g_light_rgb_brightness = (uint8_t)event->value;
            }
            app_apply_light_rgb_palette(event->index);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: WS2812 color %u",
                (unsigned)(event->index + 1U));
            break;
        case GATEWAY_UI_EVENT_NODE_RGB_CUSTOM:
            if (event->value <= 100U) {
                g_light_rgb_brightness = (uint8_t)event->value;
            }
            app_apply_light_rgb_custom(event->r, event->g, event->b);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: WS2812 RGB %u,%u,%u",
                (unsigned)event->r, (unsigned)event->g, (unsigned)event->b);
            break;
        case GATEWAY_UI_EVENT_NODE_RGB_EFFECT:
            if (event->value <= 100U) {
                g_light_rgb_brightness = (uint8_t)event->value;
            }
            app_apply_light_rgb_effect(event->index);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: WS2812 effect %u",
                (unsigned)event->index);
            break;
        case GATEWAY_UI_EVENT_SD_PROBE:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            (void)sd_card_probe_once();
            app_sd_storage_init();
            snprintf(g_sd_fatfs_ui_text, sizeof(g_sd_fatfs_ui_text), "%s", app_sd_status_text());
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: %s", g_sd_fatfs_ui_text);
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_SD_FATFS_TEST:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            app_sd_fatfs_test();
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: %s", g_sd_fatfs_ui_text);
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_SD_FATFS_LIST:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            app_sd_fatfs_list();
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: %s", g_sd_fatfs_ui_text);
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_GESTURE_READ:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            if (paj7620_read_gesture(&g_last_gesture) == ERRCODE_SUCC) {
                app_apply_gesture_action(g_last_gesture, "UI");
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: gesture %s",
                    paj7620_gesture_name(g_last_gesture));
            } else {
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: gesture read fail");
            }
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_AUDIO_TEST:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            audio_pwm_play_test(1200, 180);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: PWM audio test");
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_BUZZER_TEST:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            buzzer_beep(1500, 120);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: buzzer test");
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_TRICOLOR_TEST:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            g_led_color_index++;
            app_apply_led_index();
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: tricolor test");
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_SCENE_EXEC:
            app_execute_scene((uint8_t)event->index, "UI");
            break;
        case GATEWAY_UI_EVENT_GESTURE_AUTO_TOGGLE:
            g_gesture_auto_enabled = event->on;
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: gesture auto %s",
                g_gesture_auto_enabled ? "ON" : "OFF");
            break;
        case GATEWAY_UI_EVENT_THEME_SD_APPLY:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            app_theme_load_active();
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: %s", g_sd_fatfs_ui_text);
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_VOICE_TEST:
#if CONFIG_GATEWAY_PERIPHERAL_TEST_ENABLE
            (void)audio_voice_play(AUDIO_VOICE_BOOT_OK);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: %s", audio_voice_status_text());
#else
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: peripheral test disabled");
#endif
            break;
        case GATEWAY_UI_EVENT_DISPLAY_BRIGHTNESS:
            lcd_backlight_set_brightness((uint8_t)event->value);
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "UI: display brightness %u%%",
                (unsigned)event->value);
            break;
        default:
            break;
    }
}

static void app_apply_led_index(void)
{
    const led_demo_color_t *cfg = &g_led_palette[g_led_color_index % (sizeof(g_led_palette) / sizeof(g_led_palette[0]))];

    if (cfg->on) {
        tricolor_led_set_color(cfg->r, cfg->g, cfg->b);
        tricolor_led_turn_on();
    } else {
        tricolor_led_turn_off();
    }
}

static void key_event_callback(key_id_t key_id, key_event_type_t event_type)
{
    uint32_t start_ms = gateway_latency_now_ms();
    g_pending_key_id = key_id;
    g_pending_key_event_type = event_type;
    g_has_pending_key_event = 1;
    gateway_latency_trace("key", "enqueue", start_ms, "pending");
}

static void gateway_rx_callback(const gateway_frame_t *frame, uint16_t conn_id)
{
    uint32_t start_ms = gateway_latency_now_ms();
    static uint32_t s_sle_rx_latency_count = 0;
    unused(conn_id);

    if (frame == NULL) {
        return;
    }
    s_sle_rx_latency_count++;
    if (s_sle_rx_latency_count <= 4U || (s_sle_rx_latency_count % 128U) == 0U) {
        gateway_latency_trace("sle_rx", "frame", start_ms, "received");
    }

    app_ble_notify_frame(frame);
    mqtt_pending_handle_frame(frame);

    switch (frame->cmd) {
        case GATEWAY_CMD_HEARTBEAT_ACK:
            if (frame->payload_len >= 2) {
                g_envir_battery_percent = frame->payload[1];
            }
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Heartbeat from node %u", frame->src_addr);
            break;
        case GATEWAY_CMD_NODE_REGISTER:
            if (frame->payload_len >= 2) {
                if (frame->payload[1] == 0x01) {
                    g_light_node_addr = frame->src_addr;
                    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Light node %u register", frame->src_addr);
                } else if (frame->payload[1] == 0x02) {
                    g_envir_node_addr = frame->src_addr;
                    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Env node %u register", frame->src_addr);
                } else if (frame->payload[1] == 0x03) {
                    g_appliance_node_addr = frame->src_addr;
                    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Home node %u register", frame->src_addr);
                } else if (frame->payload[1] == 0x04) {
                    g_security_node_addr = frame->src_addr;
                    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Security node %u register", frame->src_addr);
                } else {
                    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Node %u register type %u",
                        frame->src_addr, frame->payload[1]);
                }
            }
            break;
        case GATEWAY_CMD_TEMP_HUM_REPORT:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Env report from node %u", frame->src_addr);
            break;
        case GATEWAY_CMD_SENSOR_READ_REPLY:
            app_handle_envir_frame(frame);
            break;
        case GATEWAY_CMD_PM25_REPORT:
            if (frame->payload_len >= 4) {
                g_envir_pm25_ugm3 = (uint16_t)((frame->payload[1] << 8) | frame->payload[0]);
                g_envir_pm10_ugm3 = (uint16_t)((frame->payload[3] << 8) | frame->payload[2]);
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
                    "PM2.5=%u", g_envir_pm25_ugm3);
            }
            break;
        case GATEWAY_CMD_UV_REPORT:
            if (frame->payload_len >= 3) {
                g_envir_uv_index = frame->payload[0];
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
                    "UV=%u", g_envir_uv_index);
            }
            break;
        case GATEWAY_CMD_PRESSURE_REPORT:
            if (frame->payload_len >= 4) {
                g_envir_pressure_pa = (int32_t)((frame->payload[0] << 24) |
                    (frame->payload[1] << 16) | (frame->payload[2] << 8) | frame->payload[3]);
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
                    "P=%ldPa", (long)g_envir_pressure_pa);
            }
            break;
        case GATEWAY_CMD_LIGHT_STATE_REPORT:
            app_handle_light_state_frame(frame);
            break;
        case GATEWAY_CMD_RELAY_STATE_REPORT:
            app_handle_appliance_state_frame(frame);
            break;
        case GATEWAY_CMD_SECURITY_STATE_REPORT:
            app_handle_security_state_frame(frame);
            break;
        case GATEWAY_CMD_ALARM_REPORT:
            app_handle_alarm_report_frame(frame);
            break;
        case GATEWAY_CMD_COMMON_ACK:
            if (frame->payload_len >= 2) {
                if (frame->payload[0] == GATEWAY_CMD_PARAM_CONFIG && frame->payload[1] != 0) {
                    g_appliance_ir_learning = false;
                }
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Ack 0x%02X -> %u",
                    frame->payload[0], frame->payload[1]);
            }
            break;
        case GATEWAY_CMD_PARAM_CONFIG_ACK:
            if (frame->payload_len >= 1) {
                g_appliance_ir_learning = (frame->payload[0] != 0);
                snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Param cfg %s",
                    frame->payload[0] == 0 ? "ok" : "fail");
            }
            break;
        default:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Frame 0x%02X from node %u",
                frame->cmd, frame->src_addr);
            break;
    }
}

#if CONFIG_GATEWAY_BLE_ENABLE
static void ble_gateway_rx_callback(const gateway_frame_t *frame)
{
    app_dispatch_gateway_frame(frame);
}
#endif

static bool mqtt_text_has(const char *topic, const char *payload, const char *needle)
{
    return ((topic != NULL && strstr(topic, needle) != NULL) ||
        (payload != NULL && strstr(payload, needle) != NULL));
}

static bool mqtt_text_is(const char *payload, const char *word)
{
    return (payload != NULL && strcmp(payload, word) == 0);
}

static bool mqtt_extract_u8_from_text(const char *text, const char *key, uint8_t *value)
{
    const char *pos;
    unsigned int parsed = 0;
    bool has_digit = false;

    if (text == NULL || key == NULL || value == NULL) {
        return false;
    }

    pos = strstr(text, key);
    if (pos == NULL) {
        return false;
    }

    pos += strlen(key);
    while (*pos != '\0' && *pos != ':' && *pos != '=' && *pos != '/') {
        pos++;
    }
    if (*pos == '\0') {
        return false;
    }
    pos++;

    while (*pos == ' ' || *pos == '"' || *pos == '\'') {
        pos++;
    }

    while (*pos >= '0' && *pos <= '9') {
        has_digit = true;
        parsed = (parsed * 10U) + (unsigned int)(*pos - '0');
        if (parsed > 255U) {
            parsed = 255U;
            break;
        }
        pos++;
    }

    if (!has_digit) {
        return false;
    }

    *value = (uint8_t)parsed;
    return true;
}

static bool mqtt_extract_u8(const char *topic, const char *payload, const char *key, uint8_t *value)
{
    if (mqtt_extract_u8_from_text(payload, key, value)) {
        return true;
    }
    return mqtt_extract_u8_from_text(topic, key, value);
}

static uint8_t mqtt_percent_limit(uint8_t value)
{
    return (value > 100U) ? 100U : value;
}

static bool mqtt_to_index(uint8_t raw, uint8_t count, uint8_t *index)
{
    if (index == NULL || count == 0U) {
        return false;
    }
    if (raw == 0U) {
        *index = 0;
        return true;
    }
    if (raw <= count) {
        *index = (uint8_t)(raw - 1U);
        return true;
    }
    return false;
}

static bool mqtt_read_switch(const char *topic, const char *payload, bool *on)
{
    if (on == NULL) {
        return false;
    }

    if (mqtt_text_is(payload, "off") ||
        mqtt_text_is(payload, "false") ||
        mqtt_text_has(topic, payload, "/off") ||
        mqtt_text_has(topic, payload, "_off") ||
        mqtt_text_has(topic, payload, "\"on\":0") ||
        mqtt_text_has(topic, payload, "\"on\":false") ||
        mqtt_text_has(topic, payload, "\"state\":0") ||
        mqtt_text_has(topic, payload, "\"power\":0")) {
        *on = false;
        return true;
    }

    if (mqtt_text_is(payload, "on") ||
        mqtt_text_is(payload, "true") ||
        mqtt_text_has(topic, payload, "/on") ||
        mqtt_text_has(topic, payload, "_on") ||
        mqtt_text_has(topic, payload, "\"on\":1") ||
        mqtt_text_has(topic, payload, "\"on\":true") ||
        mqtt_text_has(topic, payload, "\"state\":1") ||
        mqtt_text_has(topic, payload, "\"power\":1")) {
        *on = true;
        return true;
    }

    return false;
}

static bool mqtt_apply_light_command(const char *topic, const char *payload)
{
    errcode_t ret;
    uint8_t value;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t effect;
    bool on;
    uint8_t target = 0xFF;

    if (mqtt_text_has(topic, payload, "ws2812") || mqtt_text_has(topic, payload, "rgb")) {
        g_mqtt_command_matched = true;
        if (mqtt_extract_u8(topic, payload, "r", &r) &&
            mqtt_extract_u8(topic, payload, "g", &g) &&
            mqtt_extract_u8(topic, payload, "b", &b)) {
            g_light_rgb_r = r;
            g_light_rgb_g = g;
            g_light_rgb_b = b;
            g_light_rgb_on = 1U;
        }
        if (mqtt_extract_u8(topic, payload, "brightness", &value) ||
            mqtt_extract_u8(topic, payload, "bright", &value)) {
            g_light_rgb_brightness = mqtt_percent_limit(value);
        }
        if (mqtt_extract_u8(topic, payload, "effect", &effect)) {
            g_light_rgb_effect = effect;
        }
        if (mqtt_read_switch(topic, payload, &on)) {
            g_light_rgb_on = on ? 1U : 0U;
        }
        mqtt_pending_begin(g_light_node_addr, GATEWAY_CMD_WS2812_CTRL, GATEWAY_CMD_LIGHT_STATE_REPORT);
        app_send_light_rgb();
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
            "MQTT: WS2812 %s %u,%u,%u",
            g_light_rgb_on ? "ON" : "OFF", g_light_rgb_r, g_light_rgb_g, g_light_rgb_b);
        return mqtt_pending_wait();
    }

    if (mqtt_extract_u8(topic, payload, "brightness", &value) ||
        mqtt_extract_u8(topic, payload, "bright", &value)) {
        g_mqtt_command_matched = true;
        g_light_brightness_percent = mqtt_percent_limit(value);
        mqtt_pending_begin(g_light_node_addr, GATEWAY_CMD_SYNC_LIGHT_GROUP, GATEWAY_CMD_LIGHT_STATE_REPORT);
        app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
            "MQTT: brightness %u%%", g_light_brightness_percent);
        return mqtt_pending_wait();
    }

    if (mqtt_extract_u8(topic, payload, "cct", &value)) {
        g_mqtt_command_matched = true;
        g_light_cct_percent = mqtt_percent_limit(value);
        mqtt_pending_begin(g_light_node_addr, GATEWAY_CMD_SYNC_LIGHT_GROUP, GATEWAY_CMD_LIGHT_STATE_REPORT);
        app_send_light_group(g_light_brightness_percent, g_light_cct_percent);
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
            "MQTT: CCT %u%%", g_light_cct_percent);
        return mqtt_pending_wait();
    }

    if (mqtt_text_has(topic, payload, "light") && mqtt_read_switch(topic, payload, &on)) {
        g_mqtt_command_matched = true;
        g_light_relay_state = on ? 1U : 0U;
        mqtt_pending_begin(g_light_node_addr,
            on ? GATEWAY_CMD_LIGHT_ON : GATEWAY_CMD_LIGHT_OFF, GATEWAY_CMD_LIGHT_STATE_REPORT);
        ret = sle_gateway_send_frame(LIGHT_GROUP_ADDR,
            on ? GATEWAY_CMD_LIGHT_ON : GATEWAY_CMD_LIGHT_OFF, &target, 1);
        if (ret != ERRCODE_SUCC) {
            g_mqtt_pending_command.active = false;
            mqtt_set_command_detail("send_failed");
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
                "MQTT: light send fail 0x%08X", ret);
            return false;
        }
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
            "MQTT: light %s", on ? "ON" : "OFF");
        return mqtt_pending_wait();
    }

    return false;
}

static bool mqtt_apply_relay_command(const char *topic, const char *payload)
{
    uint8_t raw;
    uint8_t index;
    bool on;

    if (!mqtt_text_has(topic, payload, "relay")) {
        return false;
    }
    g_mqtt_command_matched = true;

    if (!mqtt_extract_u8(topic, payload, "relay", &raw) &&
        !mqtt_extract_u8(topic, payload, "index", &raw)) {
        raw = 1;
    }
    if (!mqtt_to_index(raw, 4, &index)) {
        mqtt_set_command_detail("invalid_relay");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "MQTT: bad relay %u", raw);
        return false;
    }

    if (mqtt_read_switch(topic, payload, &on)) {
        mqtt_pending_begin(g_appliance_node_addr, GATEWAY_CMD_RELAY_CTRL, GATEWAY_CMD_RELAY_STATE_REPORT);
        app_send_appliance_relay(index, on);
        if (on) {
            g_appliance_relay_mask |= (uint8_t)(1U << index);
        } else {
            g_appliance_relay_mask &= (uint8_t)~(1U << index);
        }
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
            "MQTT: relay %u %s", (unsigned)(index + 1U), on ? "ON" : "OFF");
    } else {
        mqtt_pending_begin(g_appliance_node_addr, GATEWAY_CMD_RELAY_CTRL, GATEWAY_CMD_RELAY_STATE_REPORT);
        app_toggle_appliance_relay(index);
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
            "MQTT: relay %u toggle", (unsigned)(index + 1U));
    }
    return mqtt_pending_wait();
}

static bool mqtt_apply_ir_command(const char *topic, const char *payload)
{
    uint8_t raw;
    uint8_t slot;

    if (!mqtt_text_has(topic, payload, "ir")) {
        return false;
    }
    g_mqtt_command_matched = true;

    if (!mqtt_extract_u8(topic, payload, "slot", &raw) &&
        !mqtt_extract_u8(topic, payload, "learn", &raw) &&
        !mqtt_extract_u8(topic, payload, "send", &raw) &&
        !mqtt_extract_u8(topic, payload, "ir", &raw)) {
        raw = 1;
    }
    if (!mqtt_to_index(raw, 4, &slot)) {
        mqtt_set_command_detail("invalid_ir_slot");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "MQTT: bad IR slot %u", raw);
        return false;
    }

    if (mqtt_text_has(topic, payload, "learn")) {
        mqtt_pending_begin(g_appliance_node_addr, GATEWAY_CMD_PARAM_CONFIG, GATEWAY_CMD_RELAY_STATE_REPORT);
        app_start_appliance_ir_learn(slot);
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
            "MQTT: IR learn slot %u", (unsigned)(slot + 1U));
    } else if (mqtt_text_has(topic, payload, "send")) {
        mqtt_pending_begin(g_appliance_node_addr, GATEWAY_CMD_IR_SEND, GATEWAY_CMD_RELAY_STATE_REPORT);
        app_send_appliance_ir_slot(slot);
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text),
            "MQTT: IR send slot %u", (unsigned)(slot + 1U));
    } else {
        mqtt_set_command_detail("invalid_ir_command");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "MQTT: IR cmd ignored");
        return false;
    }

    return mqtt_pending_wait();
}

static bool mqtt_apply_command(const char *topic, const char *payload)
{
    uint8_t scene_id;

    g_mqtt_command_matched = false;
    mqtt_set_command_detail("unknown_command");

    if (mqtt_text_has(topic, payload, "scene")) {
        g_mqtt_command_matched = true;
        if (!mqtt_extract_u8(topic, payload, "scene", &scene_id) &&
            !mqtt_extract_u8(topic, payload, "id", &scene_id)) {
            scene_id = 1;
        }
        if (scene_id == 0U || scene_id > 4U) {
            mqtt_set_command_detail("invalid_scene");
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "MQTT: bad scene %u", scene_id);
            return false;
        }
        app_execute_scene(scene_id, "MQTT");
        mqtt_set_command_detail("gateway_scene_executed");
        return true;
    }

    if (mqtt_apply_light_command(topic, payload) ||
        mqtt_apply_relay_command(topic, payload) ||
        mqtt_apply_ir_command(topic, payload)) {
        return true;
    }
    if (g_mqtt_command_matched) {
        if (g_mqtt_command_detail[0] == '\0' || strcmp(g_mqtt_command_detail, "unknown_command") == 0) {
            mqtt_set_command_detail("node_failed");
        }
        return false;
    }

    if (mqtt_text_has(topic, payload, "query") || mqtt_text_has(topic, payload, "read")) {
        g_mqtt_command_matched = true;
        mqtt_pending_begin_any_status(0U, GATEWAY_CMD_RELAY_STATE_REPORT, GATEWAY_CMD_LIGHT_STATE_REPORT);
        app_query_appliance_node();
        (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_SENSOR_READ, NULL, 0);
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "MQTT: query nodes");
        return mqtt_pending_wait();
    }

    mqtt_set_command_detail("unknown_command");
    snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "MQTT: unknown cmd");
    return false;
}

static bool APP_MQTT_UNUSED_ATTR mqtt_command_callback(const char *topic, const char *payload,
    char *result_detail, uint32_t result_detail_len)
{
    bool ok;
    osal_printk("[gateway] mqtt cmd topic=%s payload=%s\r\n",
        (topic != NULL) ? topic : "", (payload != NULL) ? payload : "");
    ok = mqtt_apply_command(topic, payload);
    if (result_detail != NULL && result_detail_len > 0U) {
        (void)snprintf(result_detail, result_detail_len, "%s", g_mqtt_command_detail);
    }
    return ok;
}

static void gateway_event_callback(const sle_gateway_event_info_t *info)
{
    if (info == NULL) {
        return;
    }

    switch (info->event) {
        case SLE_GATEWAY_EVENT_READY:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "SLE ready");
            break;
        case SLE_GATEWAY_EVENT_SCAN_STARTED:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "SLE scanning...");
            break;
        case SLE_GATEWAY_EVENT_NODE_FOUND:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Node found, connecting");
            break;
        case SLE_GATEWAY_EVENT_NODE_CONNECTED:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Node connected, waiting data");
            break;
        case SLE_GATEWAY_EVENT_NODE_DISCONNECTED:
            if (info->node_addr == g_envir_node_addr) {
                g_envir_node_addr = 0;
            }
            if (info->node_addr == g_light_node_addr) {
                g_light_node_addr = 0;
                g_light_rgb_online = false;
            }
            if (info->node_addr == g_appliance_node_addr) {
                g_appliance_node_addr = 0;
                g_appliance_relay_mask = 0;
                g_appliance_last_local_key = 0;
                g_appliance_ir_code_len = 0;
                g_appliance_ir_slot_mask = 0;
                g_appliance_ir_active_slot = 0;
                g_appliance_ir_learning = false;
            }
            if (info->node_addr == g_security_node_addr) {
                g_security_node_addr = 0;
                g_security_door_open = false;
                g_security_water_alarm = false;
                g_security_smoke_alarm = false;
                g_security_button_alarm = false;
                g_security_alarm_active = false;
                g_security_alarm_type = 0;
                g_security_alarm_level = 0;
            }
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Node disconnected, rescanning");
            break;
        case SLE_GATEWAY_EVENT_FRAME_TX:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Frame sent");
            break;
        case SLE_GATEWAY_EVENT_ERROR:
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "SLE err %d", info->status);
            break;
        default:
            break;
    }
}

static void app_process_pending_key_event(void)
{
    key_id_t key_id;
    key_event_type_t event_type;
    gateway_page_id_t page_id;

    if (!g_has_pending_key_event) {
        return;
    }

    key_id = g_pending_key_id;
    event_type = g_pending_key_event_type;
    g_has_pending_key_event = 0;
    page_id = gateway_ui_get_current_page();

    if (key_id == KEY_1 && event_type == KEY_EVENT_SHORT_PRESS) {
        gateway_ui_show_page(GATEWAY_PAGE_HOME);
        gateway_ui_home_show_menu();
        snprintf(g_last_key_text, sizeof(g_last_key_text), "K1 short: Home");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: home menu");
        return;
    }

    if (key_id == KEY_1 && event_type == KEY_EVENT_LONG_PRESS) {
        gateway_ui_show_status_overlay();
        snprintf(g_last_key_text, sizeof(g_last_key_text), "K1 long: Status");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: status overlay");
        return;
    }

    if (key_id == KEY_2 && event_type == KEY_EVENT_SHORT_PRESS) {
        if (page_id != GATEWAY_PAGE_HOME) {
            gateway_ui_show_page(GATEWAY_PAGE_HOME);
            if (!gateway_ui_home_is_dashboard()) {
                gateway_ui_home_toggle_dashboard();
            }
        } else {
            gateway_ui_home_toggle_dashboard();
        }
        snprintf(g_last_key_text, sizeof(g_last_key_text), "K2 short: Dashboard");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: dashboard toggle");
        return;
    }

    if (key_id == KEY_2 && event_type == KEY_EVENT_LONG_PRESS) {
        gateway_ui_show_page(GATEWAY_PAGE_PERIPHERALS);
        snprintf(g_last_key_text, sizeof(g_last_key_text), "K2 long: Settings");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: settings page");
        return;
    }

    if (key_id == KEY_3 && event_type == KEY_EVENT_SHORT_PRESS) {
        if (page_id == GATEWAY_PAGE_LIGHTING) {
            uint8_t target = 0xFF;
            g_light_relay_state = !g_light_relay_state;
            (void)sle_gateway_send_frame(LIGHT_GROUP_ADDR,
                g_light_relay_state ? GATEWAY_CMD_LIGHT_ON : GATEWAY_CMD_LIGHT_OFF, &target, 1);
            snprintf(g_last_key_text, sizeof(g_last_key_text), "K3 short: Light %s",
                g_light_relay_state ? "ON" : "OFF");
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: toggle lighting");
            return;
        }
        if (page_id == GATEWAY_PAGE_APPLIANCE) {
            app_toggle_appliance_relay(0);
            snprintf(g_last_key_text, sizeof(g_last_key_text), "K3 short: Relay1");
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: toggle relay 1");
            return;
        }
        if (page_id == GATEWAY_PAGE_SECURITY) {
            app_send_security_arm(!g_security_armed);
            snprintf(g_last_key_text, sizeof(g_last_key_text), "K3 short: Arm %s",
                !g_security_armed ? "ON" : "OFF");
            snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: security arm toggle");
            return;
        }
        app_execute_scene(1, "Key");
        snprintf(g_last_key_text, sizeof(g_last_key_text), "K3 short: Scene Home");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: execute home scene");
        return;
    }

    if (key_id == KEY_3 && event_type == KEY_EVENT_LONG_PRESS) {
        static const uint8_t scenes[] = { 1, 2, 3, 4 };
        uint8_t scene_id = scenes[g_key_scene_cursor % (sizeof(scenes) / sizeof(scenes[0]))];

        g_key_scene_cursor = (uint8_t)((g_key_scene_cursor + 1U) % (sizeof(scenes) / sizeof(scenes[0])));
        app_execute_scene(scene_id, "Key");
        snprintf(g_last_key_text, sizeof(g_last_key_text), "K3 long: Scene %u", scene_id);
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: cycle scene %u", scene_id);
        return;
    }

    if (event_type == KEY_EVENT_COMBO_PRESS) {
        gateway_ui_show_notifications();
        snprintf(g_last_key_text, sizeof(g_last_key_text), "Combo: Notifications");
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "Key: notifications");
        return;
    }
}

static void lcdv427_lvgl_task(void * arg)
{
    unused(arg);
    osal_printk("LCDV427 LVGL task start!\r\n");

    osal_printk("Initializing LVGL...\r\n");
    lv_init();
    osal_printk("LVGL initialized!\r\n");

    osal_printk("Initializing timer...\r\n");
    uapi_timer_init();
    uapi_timer_adapter(TIMER_INDEX, TIMER_1_IRQN, TIMER_PRIORITY);
    uapi_timer_create(TIMER_INDEX, &timer_handle);
    uapi_timer_start(timer_handle, TICK_US, TimerCallback, 0);
    osal_printk("Timer initialized!\r\n");

    osal_printk("Initializing tricolor LED...\r\n");
    tricolor_led_init();
    tricolor_led_turn_off();

    osal_printk("Initializing buzzer...\r\n");
    buzzer_init();

    osal_printk("Initializing key driver...\r\n");
    key_driver_init();
    key_driver_register_callback(key_event_callback);

    osal_printk("Loading gateway runtime config...\r\n");
    gateway_config_init();
    (void)gateway_time_init();

#if CONFIG_GATEWAY_MQTT_ENABLE
    osal_printk("Initializing MQTT bridge...\r\n");
    gateway_mqtt_register_command_callback(mqtt_command_callback);
    gateway_mqtt_start();
    gateway_mqtt_wait_ready(MQTT_BOOT_WAIT_MS);
#elif CONFIG_GATEWAY_HTTP_ENABLE
    osal_printk("MQTT disabled; applying WiFi config for HTTP...\r\n");
    app_request_runtime_network_apply();
    app_process_runtime_network_apply();
#else
    osal_printk("WiFi/MQTT/HTTP network path disabled by Kconfig\r\n");
#endif

#if CONFIG_GATEWAY_HTTP_ENABLE
    osal_printk("Starting HTTP web server...\r\n");
    gateway_webserver_start(CONFIG_GATEWAY_WEB_PORT);
#else
    osal_printk("HTTP web server disabled by Kconfig\r\n");
#endif

    osal_printk("Initializing SLE gateway...\r\n");
    sle_gateway_register_rx_callback(gateway_rx_callback);
    sle_gateway_register_event_callback(gateway_event_callback);
    if (sle_gateway_init() != ERRCODE_SUCC) {
        snprintf(g_gateway_status_text, sizeof(g_gateway_status_text), "SLE init failed");
    }

#if CONFIG_GATEWAY_RADAR_ENABLE
    osal_printk("Scheduling radar presence detection...\r\n");
    app_process_radar_init();
#else
    osal_printk("Radar presence detection disabled by Kconfig\r\n");
#endif

#if CONFIG_GATEWAY_BLE_ENABLE
    osal_printk("Initializing BLE phone bridge...\r\n");
    ble_gateway_server_register_rx_callback(ble_gateway_rx_callback);
    app_hr_init();
#else
    osal_printk("BLE phone bridge disabled by Kconfig\r\n");
#endif

    osal_printk("Initializing display port...\r\n");
    lv_port_disp_init();
    osal_printk("Display port initialized!\r\n");

    osal_printk("Initializing input device port...\r\n");
    lv_port_indev_init();
    osal_printk("Input device port initialized!\r\n");

    osal_printk("Initializing gateway peripherals...\r\n");
    (void)sd_card_probe_init();
    (void)sd_card_probe_once();
    app_sd_storage_init();
    (void)paj7620_init();
    (void)audio_pwm_init();
    (void)audio_voice_init();

    gateway_ui_create(lv_screen_active());
    gateway_ui_register_event_callback(app_handle_ui_event);
    app_update_peripheral_ui();
    osal_printk("Gateway UI demo created!\r\n");

    osal_printk("Starting LVGL timer handler...\r\n");
    while(1) {
        uint32_t wait_ms;

        key_driver_task();
        app_process_pending_key_event();
#if CONFIG_GATEWAY_BLE_ENABLE && CONFIG_GATEWAY_HEART_RATE_ENABLE
        app_update_heart_rate_page_state();
#endif
        buzzer_process();
        audio_pwm_process();
        audio_voice_process();
        tricolor_led_process_pending();
        app_process_runtime_network_apply();
        gateway_time_process();
        sle_gateway_process();
        app_process_auto_gesture();
        app_process_radar_init();
        app_process_radar_presence();
#if CONFIG_GATEWAY_BLE_ENABLE && CONFIG_GATEWAY_HEART_RATE_ENABLE
        app_hr_process();
#endif
        app_update_peripheral_ui();
        app_update_gateway_ui();
        wait_ms = lv_timer_handler();
        if (wait_ms == LV_NO_TIMER_READY || wait_ms > 10) {
            wait_ms = 10;
        } else if (wait_ms == 0) {
            wait_ms = 1;
        }
        osal_msleep(wait_ms);
    }
}

static void lcdv427_entry(void)
{
    osThreadAttr_t attr;

    attr.name = "LCDV427_LVGL_Task";
    attr.attr_bits = 0U;
    attr.cb_mem = NULL;
    attr.cb_size = 0U;
    attr.stack_mem = NULL;
    attr.stack_size = LCD_TASK_STACK_SIZE;
    attr.priority = (osPriority_t)LCD_TASK_PRIO;

    if(osThreadNew((osThreadFunc_t)lcdv427_lvgl_task, NULL, &attr) == NULL) {
        osal_printk("LCDV427 LVGL task create failed!\r\n");
    } else {
        osal_printk("LCDV427 LVGL task create success!\r\n");
    }
}

app_run(lcdv427_entry);
