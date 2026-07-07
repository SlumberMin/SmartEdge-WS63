#ifndef GATEWAY_UI_H
#define GATEWAY_UI_H

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    GATEWAY_PAGE_HOME = 0,
    GATEWAY_PAGE_SCENE,
    GATEWAY_PAGE_ENVIRONMENT,
    GATEWAY_PAGE_LIGHTING,
    GATEWAY_PAGE_APPLIANCE,
    GATEWAY_PAGE_SECURITY,
    GATEWAY_PAGE_DEVICES,
    GATEWAY_PAGE_HEART_RATE,
    GATEWAY_PAGE_PERIPHERALS,
} gateway_page_id_t;

typedef struct {
    bool wifi_online;
    bool sle_online;
    bool sync_active;
    bool radar_present;
    uint8_t radar_target_count;
    int16_t radar_nearest_cm;
    uint8_t battery_percent;
    uint8_t online_devices;
    uint8_t alerts;
    uint16_t light_brightness;
    uint8_t light_cct_percent;
    bool light_on;
    bool light_online;
    bool light_rgb_online;
    bool light_rgb_on;
    uint8_t light_rgb_brightness;
    uint8_t light_rgb_r;
    uint8_t light_rgb_g;
    uint8_t light_rgb_b;
    uint8_t light_rgb_effect;
    bool appliance_online;
    bool appliance_ir_learning;
    uint8_t appliance_node_addr;
    uint8_t appliance_relay_mask;
    uint8_t appliance_last_local_key;
    uint8_t appliance_ir_code_len;
    uint8_t appliance_ir_slot_mask;
    uint8_t appliance_ir_active_slot;
    bool security_online;
    uint8_t security_node_addr;
    bool security_door_open;
    bool security_water_alarm;
    bool security_smoke_alarm;
    bool security_button_alarm;
    bool security_armed;
    bool security_alarm_active;
    uint8_t security_alarm_type;
    uint8_t security_alarm_level;
    uint16_t env_temperature_tenths;
    uint16_t env_humidity_tenths;
    uint16_t env_light_lux;
    bool env_online;
    uint16_t co2_ppm;           /* reserved: SGP30 disabled */
    uint16_t tvoc_ppb;          /* reserved: SGP30 disabled */
    uint16_t pm25_ugm3;         /* PM2.5浓度 (μg/m³) */
    uint16_t pm10_ugm3;         /* reserved: DC01当前只输出PM2.5 */
    uint8_t uv_index;           /* UV指数 (0~15) */
    int32_t pressure_pa;        /* 气压 (Pa) */
    uint8_t heart_rate_bpm;
    int8_t heart_rate_rssi;
    bool heart_rate_online;
    bool rgb_on;
    uint8_t rgb_r;
    uint8_t rgb_g;
    uint8_t rgb_b;
    bool buzzer_busy;
    bool sd_present;
    bool sd_ready;
    bool sd_storage_ready;
    const char *sd_status_text;
    bool gesture_ready;
    uint8_t gesture_last;
    const char *gesture_status_text;
    bool audio_pwm_ready;
    bool audio_pwm_active;
    const char *audio_status_text;
    bool mqtt_configured;
    bool ble_ready;
    bool ble_connected;
    bool gesture_auto_enabled;
    bool heart_rate_enabled;
    bool http_enabled;
    bool peripheral_test_enabled;
    const char *wifi_ssid_text;
    const char *wifi_ip_text;
    const char *mqtt_broker_text;
    const char *scene_name;
    const char *room_name;
    const char *status_text;
    const char *last_key_text;
} gateway_ui_state_t;

typedef enum {
    GATEWAY_UI_EVENT_LIGHT_POWER = 0,
    GATEWAY_UI_EVENT_LIGHT_BRIGHTNESS,
    GATEWAY_UI_EVENT_LIGHT_CCT,
    GATEWAY_UI_EVENT_RELAY_TOGGLE,
    GATEWAY_UI_EVENT_IR_START_LEARN,
    GATEWAY_UI_EVENT_IR_SEND_DEMO,
    GATEWAY_UI_EVENT_RS485_TEST,
    GATEWAY_UI_EVENT_NODE_RGB_TOGGLE,
    GATEWAY_UI_EVENT_NODE_RGB_COLOR,
    GATEWAY_UI_EVENT_NODE_RGB_CUSTOM,
    GATEWAY_UI_EVENT_NODE_RGB_EFFECT,
    GATEWAY_UI_EVENT_SD_PROBE,
    GATEWAY_UI_EVENT_SD_FATFS_TEST,
    GATEWAY_UI_EVENT_SD_FATFS_LIST,
    GATEWAY_UI_EVENT_GESTURE_READ,
    GATEWAY_UI_EVENT_AUDIO_TEST,
    GATEWAY_UI_EVENT_BUZZER_TEST,
    GATEWAY_UI_EVENT_TRICOLOR_TEST,
    GATEWAY_UI_EVENT_SCENE_EXEC,
    GATEWAY_UI_EVENT_GESTURE_AUTO_TOGGLE,
    GATEWAY_UI_EVENT_THEME_SD_APPLY,
    GATEWAY_UI_EVENT_VOICE_TEST,
    GATEWAY_UI_EVENT_DISPLAY_BRIGHTNESS,
} gateway_ui_event_type_t;

typedef struct {
    gateway_ui_event_type_t type;
    uint8_t index;
    uint16_t value;
    bool on;
    uint8_t r;
    uint8_t g;
    uint8_t b;
} gateway_ui_event_t;

typedef void (*gateway_ui_event_callback_t)(const gateway_ui_event_t *event);

void gateway_ui_create(lv_obj_t *parent);
void gateway_ui_register_event_callback(gateway_ui_event_callback_t callback);
void gateway_ui_set_state(const gateway_ui_state_t *state);
void gateway_ui_get_state(gateway_ui_state_t *state);
void gateway_ui_set_scene_name(const char *scene_name);
void gateway_ui_set_status_text(const char *status_text);
void gateway_ui_set_online_devices(uint8_t devices);
void gateway_ui_set_alerts(uint8_t alerts);
void gateway_ui_set_radar_present(bool present);
void gateway_ui_set_environment(uint16_t temp_tenths, uint16_t hum_tenths, uint16_t light_lux, uint16_t co2_ppm,
    uint16_t tvoc_ppb);
void gateway_ui_set_heart_rate(uint8_t heart_rate_bpm, int8_t rssi, bool online);
void gateway_ui_set_light_brightness(uint16_t brightness);
void gateway_ui_set_peripherals(bool rgb_on, uint8_t red, uint8_t green, uint8_t blue, bool buzzer_busy,
    const char *last_key_text);
void gateway_ui_show_page(gateway_page_id_t page_id);
gateway_page_id_t gateway_ui_get_current_page(void);
void gateway_ui_home_toggle_dashboard(void);
void gateway_ui_home_show_menu(void);
bool gateway_ui_home_is_dashboard(void);
void gateway_ui_show_status_overlay(void);
void gateway_ui_show_notifications(void);

#ifdef __cplusplus
}
#endif

#endif
