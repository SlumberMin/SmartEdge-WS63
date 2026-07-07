#include "gateway_ui.h"
#include "gateway_time.h"
#include "gateway_latency.h"

#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(font_cn_12);
LV_FONT_DECLARE(font_cn_16);
LV_FONT_DECLARE(font_cn_24);

#define UI_SCREEN_W 240
#define UI_SCREEN_H 296
#define UI_SIDE_PAD 12
#define UI_TOP_PAD 8
#define UI_CARD_RADIUS 8
#define UI_CARD_GAP 8
#define UI_MENU_CARD_H 54
#define UI_PANEL_W (UI_SCREEN_W - (UI_SIDE_PAD * 2))
#define UI_HALF_W ((UI_PANEL_W - UI_CARD_GAP) / 2)
#define UI_STATUS_GRID_H 66
#define UI_OVERLAY_PAD 16
#define UI_HEART_BAR_COUNT 20
#define UI_NOTIF_COUNT 4
#define UI_CONN_COUNT 6
#define UI_ACTION_COUNT 10
#define UI_THEME_COUNT 4
#define UI_MENU_COUNT 7
#define UI_SCENE_COUNT 4
#define UI_LIGHT_CARD_COUNT 2
#define UI_RGB_COLOR_COUNT 12
#define UI_RGB_EFFECT_COUNT 6
#define UI_RGB_WHEEL_SIZE 136
#define UI_RGB_WHEEL_CENTER (UI_RGB_WHEEL_SIZE / 2)
#define UI_RGB_WHEEL_OUTER_R 64
#define UI_RGB_WHEEL_INNER_R 38
#define UI_ENV_CARD_COUNT 9
#define UI_RELAY_COUNT 4
#define UI_IR_SLOT_COUNT 4
#define UI_EDGE_GESTURE_ZONE 44
#define UI_OVERLAY_SWIPE_THRESHOLD 26

#define C_WHITE 0xF5F7FA
#define C_TEXT 0xE7EDF5
#define C_DIM 0x8D99AA
#define C_DIM2 0x5B6473
#define C_LINE 0x243243
#define C_PANEL 0x142230
#define C_PANEL_SOFT 0x18283A
#define C_PANEL_ALT 0x1D3148
#define C_BLACK 0x04070C
#define C_GREEN 0x49D17E
#define C_ORANGE 0xFB923C
#define C_RED 0xF87171
#define C_YELLOW 0xF6C453
#define C_BLUE 0x4A8CF6
#define C_PURPLE 0x7B7DF5
#define C_CYAN 0x34D3D1
#define C_GRAY 0x748296

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint32_t hex;
    const char *name_en;
    const char *name_cn;
} ui_rgb_palette_t;

typedef struct {
    const char *name_en;
    const char *name_cn;
} ui_rgb_effect_t;

static const ui_rgb_palette_t g_ui_rgb_palette[UI_RGB_COLOR_COUNT] __attribute__((unused)) = {
    {255, 181, 90, 0xFFB55A, "Warm", "暖"},
    {255, 59, 48, 0xFF3B30, "Red", "红"},
    {255, 138, 0, 0xFF8A00, "Orange", "橙"},
    {255, 214, 10, 0xFFD60A, "Yellow", "黄"},
    {48, 209, 88, 0x30D158, "Green", "绿"},
    {0, 199, 190, 0x00C7BE, "Cyan", "青"},
    {100, 210, 255, 0x64D2FF, "Sky", "天蓝"},
    {10, 132, 255, 0x0A84FF, "Blue", "蓝"},
    {94, 92, 230, 0x5E5CE6, "Indigo", "靛"},
    {191, 90, 242, 0xBF5AF2, "Purple", "紫"},
    {255, 45, 85, 0xFF2D55, "Pink", "粉"},
    {255, 255, 255, 0xFFFFFF, "White", "白"},
};

static const ui_rgb_effect_t g_ui_rgb_effects[UI_RGB_EFFECT_COUNT] = {
    {"Static", "纯色"},
    {"Rainbow", "彩虹"},
    {"Breathe", "呼吸"},
    {"Chase", "追逐"},
    {"Flow", "流光"},
    {"Sparkle", "星河"},
};

typedef enum {
    UI_THEME_AURORA = 0,
    UI_THEME_SUNSET,
    UI_THEME_FOREST,
    UI_THEME_OCEAN,
} ui_theme_id_t;

typedef enum {
    FONT_CAPTION = 0,
    FONT_BODY,
    FONT_TITLE,
    FONT_NUMERIC,
    FONT_HINT,
} ui_font_role_t;

typedef enum {
    SLIDER_LIGHT_BRIGHTNESS = 0,
    SLIDER_LIGHT_CCT,
    SLIDER_DISPLAY_BRIGHTNESS,
} ui_slider_id_t;

typedef enum {
    HOME_VIEW_MENU = 0,
    HOME_VIEW_DASHBOARD,
} home_view_t;

typedef struct {
    gateway_page_id_t page_id;
    const char *icon;
    uint32_t icon_color;
    const char *name_en;
    const char *name_cn;
} menu_item_t;

typedef struct {
    uint32_t bg_top;
    uint32_t bg_bottom;
    uint32_t glow_a;
    uint32_t glow_b;
    uint32_t accent;
} ui_theme_t;

static const menu_item_t g_menu_items[UI_MENU_COUNT] = {
    { GATEWAY_PAGE_SCENE, "S", C_BLUE, "Scenes", "场景模式" },
    { GATEWAY_PAGE_LIGHTING, "L", C_ORANGE, "Lighting", "照明控制" },
    { GATEWAY_PAGE_ENVIRONMENT, "E", C_GREEN, "Environment", "环境监测" },
    { GATEWAY_PAGE_APPLIANCE, "A", C_PURPLE, "Appliances", "家电控制" },
    { GATEWAY_PAGE_SECURITY, "D", C_RED, "Security", "安防门窗" },
    { GATEWAY_PAGE_HEART_RATE, "H", C_RED, "Heart Rate", "心率监测" },
    { GATEWAY_PAGE_PERIPHERALS, "G", C_GRAY, "Settings", "系统设置" },
};

static const ui_theme_t g_themes[UI_THEME_COUNT] = {
    { 0x0A0E1A, 0x15263B, 0x2A79E8, 0x8142F2, 0x4A8CF6 },
    { 0x190C0C, 0x35161E, 0xF97316, 0xF43F5E, 0xFB923C },
    { 0x0A170F, 0x143221, 0x30B566, 0x1D8E54, 0x49D17E },
    { 0x08111E, 0x10263D, 0x0EA5E9, 0x2563EB, 0x34D3D1 },
};

static gateway_ui_state_t g_state = {
    .wifi_online = false,
    .sle_online = false,
    .sync_active = false,
    .radar_present = false,
    .radar_target_count = 0,
    .radar_nearest_cm = 0,
    .battery_percent = 96,
    .online_devices = 0,
    .alerts = 0,
    .light_brightness = 0,
    .light_cct_percent = 0,
    .light_on = false,
    .light_online = false,
    .light_rgb_online = false,
    .light_rgb_on = false,
    .light_rgb_brightness = 80,
    .light_rgb_r = 255,
    .light_rgb_g = 180,
    .light_rgb_b = 80,
    .light_rgb_effect = 0,
    .appliance_online = false,
    .appliance_ir_learning = false,
    .appliance_node_addr = 0,
    .appliance_relay_mask = 0,
    .appliance_last_local_key = 0,
    .appliance_ir_code_len = 0,
    .appliance_ir_slot_mask = 0,
    .appliance_ir_active_slot = 0,
    .security_online = false,
    .security_node_addr = 0,
    .security_door_open = false,
    .security_water_alarm = false,
    .security_smoke_alarm = false,
    .security_button_alarm = false,
    .security_armed = false,
    .security_alarm_active = false,
    .security_alarm_type = 0,
    .security_alarm_level = 0,
    .env_temperature_tenths = 0,
    .env_humidity_tenths = 0,
    .env_light_lux = 0,
    .env_online = false,
    .co2_ppm = 0,
    .tvoc_ppb = 0,
    .heart_rate_bpm = 0,
    .heart_rate_rssi = 0,
    .heart_rate_online = false,
    .rgb_on = false,
    .rgb_r = 0,
    .rgb_g = 0,
    .rgb_b = 0,
    .buzzer_busy = false,
    .sd_present = false,
    .sd_ready = false,
    .sd_storage_ready = false,
    .sd_status_text = "SD idle",
    .gesture_ready = false,
    .gesture_last = 0,
    .gesture_status_text = "PAJ idle",
    .audio_pwm_ready = false,
    .audio_pwm_active = false,
    .audio_status_text = "PWM idle",
    .heart_rate_enabled = true,
    .ble_ready = false,
    .http_enabled = true,
    .peripheral_test_enabled = true,
    .wifi_ssid_text = "Not configured",
    .wifi_ip_text = "0.0.0.0",
    .mqtt_broker_text = "Not configured",
    .scene_name = "Good Evening",
    .room_name = "Living Room",
    .status_text = "Gateway ready",
    .last_key_text = "No key event",
};

static lv_obj_t *g_root;
static gateway_page_id_t g_current_page = GATEWAY_PAGE_HOME;
static bool g_lang_cn = false;
static bool g_status_overlay_visible = false;
static bool g_notif_overlay_visible = false;
static ui_theme_id_t g_theme = UI_THEME_AURORA;
static uint8_t g_cfg_display_brightness = 80;
static bool g_light_main_on = true;
static bool g_light_aux_on = false;
static uint8_t g_heart_anim_phase = 0;
static home_view_t g_home_view = HOME_VIEW_MENU;
static uint8_t g_dashboard_card_index = 0;
static uint8_t g_dashboard_anim_phase = 0;
static bool g_pointer_down = false;
static lv_point_t g_press_point = { 0, 0 };
static lv_point_t g_release_point = { 0, 0 };
static lv_timer_t *g_ui_timer = NULL;
static gateway_ui_event_callback_t g_event_cb = NULL;

static lv_obj_t *g_page_home;
static lv_obj_t *g_page_scene;
static lv_obj_t *g_page_lighting;
static lv_obj_t *g_page_environment;
static lv_obj_t *g_page_appliance;
static lv_obj_t *g_page_security;
static lv_obj_t *g_page_heart;
static lv_obj_t *g_page_settings;

static lv_obj_t *g_page_glow_a[9];
static lv_obj_t *g_page_glow_b[9];

static lv_obj_t *g_status_overlay;
static lv_obj_t *g_status_time;
static lv_obj_t *g_status_date;
static lv_obj_t *g_status_name[4];
static lv_obj_t *g_status_value[4];
static lv_obj_t *g_status_dot[4];
static lv_obj_t *g_status_hint;

static lv_obj_t *g_notif_overlay;
static lv_obj_t *g_notif_title;
static lv_obj_t *g_notif_list;
static lv_obj_t *g_notif_text[UI_NOTIF_COUNT];
static lv_obj_t *g_notif_time[UI_NOTIF_COUNT];
static lv_obj_t *g_notif_hint;

static lv_obj_t *g_home_dots[4];
static lv_obj_t *g_home_dot_text[4];
static lv_obj_t *g_home_greeting;
static lv_obj_t *g_home_subtitle;
static lv_obj_t *g_home_hint;
static lv_obj_t *g_home_list;
static lv_obj_t *g_home_menu_card[UI_MENU_COUNT];
static lv_obj_t *g_home_menu_name[UI_MENU_COUNT];
static lv_obj_t *g_home_menu_desc[UI_MENU_COUNT];
static lv_obj_t *g_home_dashboard;
static lv_obj_t *g_dash_time;
static lv_obj_t *g_dash_status_row[4];
static lv_obj_t *g_dash_status_dot[4];
static lv_obj_t *g_dash_status_label[4];
static lv_obj_t *g_dash_card;
static lv_obj_t *g_dash_card_title;
static lv_obj_t *g_dash_card_value[3];
static lv_obj_t *g_dash_card_bar[3];
static lv_obj_t *g_dash_card_anim[5];
static lv_obj_t *g_dash_bottom_card[4];
static lv_obj_t *g_dash_bottom_title[4];
static lv_obj_t *g_dash_bottom_value[4];
static lv_obj_t *g_dash_page_hint;

static lv_obj_t *g_scene_title;
static lv_obj_t *g_scene_status;
static lv_obj_t *g_scene_card[UI_SCENE_COUNT];
static lv_obj_t *g_scene_name[UI_SCENE_COUNT];
static lv_obj_t *g_scene_desc[UI_SCENE_COUNT];

static lv_obj_t *g_light_title;
static lv_obj_t *g_light_status;
static lv_obj_t *g_light_cards[UI_LIGHT_CARD_COUNT];
static lv_obj_t *g_light_card_name[UI_LIGHT_CARD_COUNT];
static lv_obj_t *g_light_card_state[UI_LIGHT_CARD_COUNT];
static lv_obj_t *g_light_slider_brightness;
static lv_obj_t *g_light_slider_cct;
static lv_obj_t *g_light_brightness_value;
static lv_obj_t *g_light_cct_value;
static lv_obj_t *g_light_brightness_label;
static lv_obj_t *g_light_cct_label;
static lv_obj_t *g_light_rgb_title;
static lv_obj_t *g_light_rgb_status;
static lv_obj_t *g_light_rgb_power_btn;
static lv_obj_t *g_light_rgb_power_text;
static lv_obj_t *g_light_rgb_color_title;
static lv_obj_t *g_light_rgb_effect_title;
static lv_obj_t *g_light_rgb_color_wheel;
static lv_obj_t *g_light_rgb_color_preview;
static lv_obj_t *g_light_rgb_effect_btn[UI_RGB_EFFECT_COUNT];
static lv_obj_t *g_light_rgb_effect_text[UI_RGB_EFFECT_COUNT];
static uint8_t g_light_rgb_wheel_buf[UI_RGB_WHEEL_SIZE * UI_RGB_WHEEL_SIZE * 2U];
static uint32_t g_light_rgb_wheel_last_send_ms = 0;

static lv_obj_t *g_env_title;
static lv_obj_t *g_env_cards[UI_ENV_CARD_COUNT];
static lv_obj_t *g_env_value[UI_ENV_CARD_COUNT];
static lv_obj_t *g_env_unit[UI_ENV_CARD_COUNT];
static lv_obj_t *g_env_label[UI_ENV_CARD_COUNT];
static lv_obj_t *g_env_status[UI_ENV_CARD_COUNT];

static lv_obj_t *g_app_title;
static lv_obj_t *g_app_cards[UI_RELAY_COUNT];
static lv_obj_t *g_app_card_name[UI_RELAY_COUNT];
static lv_obj_t *g_app_card_state[UI_RELAY_COUNT];
static lv_obj_t *g_app_ir_title;
static lv_obj_t *g_app_ir_desc;
static lv_obj_t *g_app_ir_status;
static lv_obj_t *g_app_rs485_status;
static lv_obj_t *g_app_rs485_btn_text;
static lv_obj_t *g_app_ir_slot_card[UI_IR_SLOT_COUNT];
static lv_obj_t *g_app_ir_slot_name[UI_IR_SLOT_COUNT];
static lv_obj_t *g_app_ir_slot_state[UI_IR_SLOT_COUNT];
static lv_obj_t *g_app_ir_learn_btn[UI_IR_SLOT_COUNT];
static lv_obj_t *g_app_ir_send_btn[UI_IR_SLOT_COUNT];
static lv_obj_t *g_app_ir_learn_text[UI_IR_SLOT_COUNT];
static lv_obj_t *g_app_ir_send_text[UI_IR_SLOT_COUNT];

static lv_obj_t *g_security_title;
static lv_obj_t *g_security_summary;
static lv_obj_t *g_security_status[6];
static lv_obj_t *g_security_status_value[6];

static lv_obj_t *g_heart_title;
static lv_obj_t *g_heart_value;
static lv_obj_t *g_heart_unit;
static lv_obj_t *g_heart_status;
static lv_obj_t *g_heart_device;
static lv_obj_t *g_heart_bar[UI_HEART_BAR_COUNT];
static lv_obj_t *g_heart_range_value;
static lv_obj_t *g_heart_avg_value;
static lv_obj_t *g_heart_rssi_value;

static lv_obj_t *g_settings_title;
static lv_obj_t *g_settings_sec_theme;
static lv_obj_t *g_settings_sec_lang;
static lv_obj_t *g_settings_sec_conn;
static lv_obj_t *g_settings_sec_display;
static lv_obj_t *g_settings_sec_about;
static lv_obj_t *g_settings_sec_actions;
static lv_obj_t *g_settings_theme_label;
static lv_obj_t *g_settings_lang_label;
static lv_obj_t *g_theme_dot[UI_THEME_COUNT];
static lv_obj_t *g_lang_btn_en;
static lv_obj_t *g_lang_btn_cn;
static lv_obj_t *g_lang_btn_en_text;
static lv_obj_t *g_lang_btn_cn_text;
static lv_obj_t *g_conn_name[UI_CONN_COUNT];
static lv_obj_t *g_conn_value[UI_CONN_COUNT];
static lv_obj_t *g_display_brightness_name;
static lv_obj_t *g_display_brightness_slider;
static lv_obj_t *g_display_brightness_value;
static lv_obj_t *g_about_name[3];
static lv_obj_t *g_about_value[3];
static lv_obj_t *g_action_btn[UI_ACTION_COUNT];
static lv_obj_t *g_action_btn_text[UI_ACTION_COUNT];

static const uint8_t g_settings_action_visible[] = { 9U, 7U, 8U, 6U };

static const int16_t g_heart_pattern[UI_HEART_BAR_COUNT] = {
    6, 7, 8, 10, 12, 8, 7, 6, 7, 12,
    28, 48, 30, 14, 8, 6, 7, 8, 9, 11
};

static void create_home_page(void);
static void create_status_overlay(void);
static void create_notif_overlay(void);
static void create_scene_page(void);
static void create_lighting_page(void);
static void create_environment_page(void);
static void create_appliance_page(void);
static void create_security_page(void);
static void create_heart_page(void);
static void create_settings_page(void);
static void refresh_all(void);
static void refresh_home(void);
static void refresh_home_dashboard(void);
static void refresh_home_visibility(void);
static void refresh_visible(void);
static void refresh_status_overlay(void);
static void refresh_notifications(void);
static bool page_is_complete(gateway_page_id_t page_id);
static void ensure_page_created(gateway_page_id_t page_id);
static void destroy_dynamic_page(gateway_page_id_t page_id);
static void destroy_dynamic_pages_except(gateway_page_id_t keep_page);
static void root_press_event_cb(lv_event_t *e);
static void root_release_event_cb(lv_event_t *e);
static void enable_swipe_back(lv_obj_t *obj);

static void emit_ui_event(gateway_ui_event_type_t type, uint8_t index, uint16_t value, bool on)
{
    gateway_ui_event_t event;
    uint32_t start_ms;

    if (g_event_cb == NULL) {
        return;
    }

    start_ms = gateway_latency_now_ms();
    event.type = type;
    event.index = index;
    event.value = value;
    event.on = on;
    event.r = 0;
    event.g = 0;
    event.b = 0;
    g_event_cb(&event);
    gateway_latency_trace("ui", "event", start_ms, "dispatched");
}

static void emit_ui_rgb_custom_event(uint8_t r, uint8_t g, uint8_t b)
{
    gateway_ui_event_t event;
    uint32_t start_ms;

    if (g_event_cb == NULL) {
        return;
    }

    start_ms = gateway_latency_now_ms();
    event.type = GATEWAY_UI_EVENT_NODE_RGB_CUSTOM;
    event.index = 0;
    event.value = g_state.light_rgb_brightness;
    event.on = true;
    event.r = r;
    event.g = g;
    event.b = b;
    g_event_cb(&event);
    gateway_latency_trace("ui", "rgb_custom", start_ms, "dispatched");
}

static const char *lang_text(const char *en, const char *cn)
{
    return g_lang_cn ? cn : en;
}

static uint16_t ui_abs_i32(int32_t value)
{
    return (uint16_t)(value < 0 ? -value : value);
}

static uint16_t ui_fast_atan2_deg(int32_t y, int32_t x)
{
    int32_t abs_y = (int32_t)ui_abs_i32(y) + 1;
    int32_t angle;
    int32_t r;

    if (x >= 0) {
        r = (45 * (x - abs_y)) / (x + abs_y);
        angle = 45 - r;
    } else {
        r = (45 * (x + abs_y)) / (abs_y - x);
        angle = 135 - r;
    }

    if (y < 0) {
        angle = 360 - angle;
    }
    if (angle >= 360) {
        angle -= 360;
    }
    return (uint16_t)angle;
}

static void ui_hsv_to_rgb(uint16_t hue, uint8_t *r, uint8_t *g, uint8_t *b)
{
    uint8_t region;
    uint8_t remainder;
    uint8_t q;
    uint8_t t;

    hue %= 360U;
    region = (uint8_t)(hue / 60U);
    remainder = (uint8_t)(((hue % 60U) * 255U) / 60U);
    q = (uint8_t)(255U - remainder);
    t = remainder;

    switch (region) {
        case 0:
            *r = 255;
            *g = t;
            *b = 0;
            break;
        case 1:
            *r = q;
            *g = 255;
            *b = 0;
            break;
        case 2:
            *r = 0;
            *g = 255;
            *b = t;
            break;
        case 3:
            *r = 0;
            *g = q;
            *b = 255;
            break;
        case 4:
            *r = t;
            *g = 0;
            *b = 255;
            break;
        default:
            *r = 255;
            *g = 0;
            *b = q;
            break;
    }
}

static void ui_rgb_wheel_draw(void)
{
    int32_t inner_sq = UI_RGB_WHEEL_INNER_R * UI_RGB_WHEEL_INNER_R;
    int32_t outer_sq = UI_RGB_WHEEL_OUTER_R * UI_RGB_WHEEL_OUTER_R;

    if (g_light_rgb_color_wheel == NULL) {
        return;
    }

    for (int32_t y = 0; y < UI_RGB_WHEEL_SIZE; y++) {
        for (int32_t x = 0; x < UI_RGB_WHEEL_SIZE; x++) {
            int32_t dx = x - UI_RGB_WHEEL_CENTER;
            int32_t dy = UI_RGB_WHEEL_CENTER - y;
            int32_t dist_sq = (dx * dx) + (dy * dy);
            lv_color_t color = lv_color_hex(C_PANEL_SOFT);

            if (dist_sq >= inner_sq && dist_sq <= outer_sq) {
                uint8_t r = 0;
                uint8_t g = 0;
                uint8_t b = 0;
                ui_hsv_to_rgb(ui_fast_atan2_deg(dy, dx), &r, &g, &b);
                color = lv_color_make(r, g, b);
            }
            lv_canvas_set_px(g_light_rgb_color_wheel, x, y, color, LV_OPA_COVER);
        }
    }
}

static bool ui_rgb_wheel_point_to_color(const lv_point_t *point, uint8_t *r, uint8_t *g, uint8_t *b)
{
    lv_area_t coords;
    int32_t x;
    int32_t y;
    int32_t dx;
    int32_t dy;
    int32_t dist_sq;
    lv_color32_t px;

    if (point == NULL || r == NULL || g == NULL || b == NULL || g_light_rgb_color_wheel == NULL) {
        return false;
    }

    lv_obj_get_coords(g_light_rgb_color_wheel, &coords);
    x = point->x - coords.x1;
    y = point->y - coords.y1;
    if (x < 0 || y < 0 || x >= UI_RGB_WHEEL_SIZE || y >= UI_RGB_WHEEL_SIZE) {
        return false;
    }

    dx = x - UI_RGB_WHEEL_CENTER;
    dy = y - UI_RGB_WHEEL_CENTER;
    dist_sq = (dx * dx) + (dy * dy);
    if (dist_sq < (UI_RGB_WHEEL_INNER_R * UI_RGB_WHEEL_INNER_R) ||
        dist_sq > (UI_RGB_WHEEL_OUTER_R * UI_RGB_WHEEL_OUTER_R)) {
        return false;
    }

    px = lv_canvas_get_px(g_light_rgb_color_wheel, x, y);
    *r = px.red;
    *g = px.green;
    *b = px.blue;
    return true;
}

static const lv_font_t *font_for(ui_font_role_t role)
{
    if (g_lang_cn) {
        switch (role) {
            case FONT_CAPTION:
            case FONT_HINT:
                return &font_cn_12;
            case FONT_BODY:
                return &font_cn_16;
            case FONT_TITLE:
                return &font_cn_16;
            case FONT_NUMERIC:
                return &lv_font_montserrat_24;
            default:
                return &font_cn_16;
        }
    }

    switch (role) {
        case FONT_CAPTION:
        case FONT_HINT:
            return &lv_font_montserrat_12;
        case FONT_BODY:
            return &lv_font_montserrat_16;
        case FONT_TITLE:
            return &lv_font_montserrat_24;
        case FONT_NUMERIC:
            return &lv_font_montserrat_24;
        default:
            return &lv_font_montserrat_16;
    }
}

static ui_theme_t current_theme(void)
{
    return g_themes[g_theme];
}

static lv_obj_t *create_base_obj(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    if (obj == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    return obj;
}

static lv_obj_t *create_label(lv_obj_t *parent, const char *text, uint32_t color, ui_font_role_t role)
{
    lv_obj_t *label = lv_label_create(parent);
    if (label == NULL) {
        return NULL;
    }
    lv_label_set_text(label, text != NULL ? text : "");
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(label, font_for(role), 0);
    return label;
}

static void set_label_font(lv_obj_t *label, ui_font_role_t role)
{
    if (label != NULL) {
        lv_obj_set_style_text_font(label, font_for(role), 0);
    }
}

static const lv_font_t *cn_font_for(ui_font_role_t role)
{
    switch (role) {
        case FONT_CAPTION:
        case FONT_HINT:
            return &font_cn_12;
        case FONT_NUMERIC:
            return &lv_font_montserrat_24;
        case FONT_BODY:
        case FONT_TITLE:
        default:
            return &font_cn_16;
    }
}

static void __attribute__((unused)) set_label_cn_font(lv_obj_t *label, ui_font_role_t role)
{
    if (label != NULL) {
        lv_obj_set_style_text_font(label, cn_font_for(role), 0);
    }
}

static void allow_bubble(lv_obj_t *obj)
{
    if (obj == NULL) {
        return;
    }
    lv_obj_add_flag(obj, LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_EVENT_BUBBLE);
}

static void make_clickable(lv_obj_t *obj)
{
    if (obj == NULL) {
        return;
    }
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    allow_bubble(obj);
}

static void enable_swipe_back(lv_obj_t *obj)
{
    if (obj == NULL) {
        return;
    }
    allow_bubble(obj);
    lv_obj_add_event_cb(obj, root_press_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(obj, root_release_event_cb, LV_EVENT_RELEASED, NULL);
}

static lv_obj_t *create_panel(lv_obj_t *parent, int32_t w, int32_t h)
{
    lv_obj_t *obj = create_base_obj(parent);
    if (obj == NULL) {
        return NULL;
    }
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_hex(C_PANEL), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_radius(obj, UI_CARD_RADIUS, 0);
    enable_swipe_back(obj);
    return obj;
}

static void __attribute__((unused)) style_lang_button(lv_obj_t *btn, bool active)
{
    ui_theme_t theme = current_theme();

    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(active ? theme.accent : C_LINE), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(active ? theme.accent : C_PANEL_SOFT), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
}

static void style_action_button(lv_obj_t *btn, bool primary, bool active)
{
    ui_theme_t theme = current_theme();
    uint32_t bg = primary ? theme.accent : C_PANEL_SOFT;
    uint32_t border = primary ? theme.accent : C_LINE;

    if (!active) {
        bg = C_PANEL;
        border = C_DIM2;
    }

    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(border), 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
}

static void style_slider(lv_obj_t *slider)
{
    ui_theme_t theme = current_theme();

    lv_obj_set_style_bg_color(slider, lv_color_hex(C_DIM2), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(theme.accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(C_WHITE), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(slider, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(slider, 2, LV_PART_INDICATOR);
    lv_obj_set_style_radius(slider, 6, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 0, LV_PART_MAIN);
}

static gateway_page_id_t normalize_page(gateway_page_id_t page_id)
{
    switch (page_id) {
        case GATEWAY_PAGE_HOME:
        case GATEWAY_PAGE_SCENE:
        case GATEWAY_PAGE_LIGHTING:
        case GATEWAY_PAGE_ENVIRONMENT:
        case GATEWAY_PAGE_APPLIANCE:
        case GATEWAY_PAGE_SECURITY:
        case GATEWAY_PAGE_HEART_RATE:
        case GATEWAY_PAGE_PERIPHERALS:
            return page_id;
        case GATEWAY_PAGE_DEVICES:
        default:
            return GATEWAY_PAGE_PERIPHERALS;
    }
}

static lv_obj_t *page_from_id(gateway_page_id_t page_id)
{
    switch (normalize_page(page_id)) {
        case GATEWAY_PAGE_HOME:
            return g_page_home;
        case GATEWAY_PAGE_SCENE:
            return g_page_scene;
        case GATEWAY_PAGE_LIGHTING:
            return g_page_lighting;
        case GATEWAY_PAGE_ENVIRONMENT:
            return g_page_environment;
        case GATEWAY_PAGE_APPLIANCE:
            return g_page_appliance;
        case GATEWAY_PAGE_SECURITY:
            return g_page_security;
        case GATEWAY_PAGE_HEART_RATE:
            return g_page_heart;
        case GATEWAY_PAGE_PERIPHERALS:
        default:
            return g_page_settings;
    }
}

static void format_clock(char *time_buf, size_t time_len, char *date_buf, size_t date_len)
{
    static const char *week_en[7] = {
        "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
    };
    static const char *week_cn[7] = {
        "周日", "周一", "周二", "周三", "周四", "周五", "周六"
    };
    gateway_time_t now;

    if (gateway_time_get_local(&now)) {
        uint8_t weekday = now.weekday < 7U ? now.weekday : 0U;
        snprintf(time_buf, time_len, "%02u:%02u", (unsigned)now.hour, (unsigned)now.minute);
        if (g_lang_cn) {
            snprintf(date_buf, date_len, "%u月%u日 %s",
                (unsigned)now.month, (unsigned)now.day, week_cn[weekday]);
        } else {
            snprintf(date_buf, date_len, "%04u-%02u-%02u %s",
                (unsigned)now.year, (unsigned)now.month, (unsigned)now.day, week_en[weekday]);
        }
        return;
    }

    uint32_t minutes = (21U * 60U + 42U) + (lv_tick_get() / 60000U);
    uint32_t hour = (minutes / 60U) % 24U;
    uint32_t minute = minutes % 60U;

    snprintf(time_buf, time_len, "%02u:%02u", (unsigned)hour, (unsigned)minute);
    snprintf(date_buf, date_len, "%s", g_lang_cn ? "未同步" : "Time not synced");
}

static uint8_t current_hour(void)
{
    gateway_time_t now;

    if (gateway_time_get_local(&now)) {
        return now.hour;
    }

    uint32_t minutes = (21U * 60U + 42U) + (lv_tick_get() / 60000U);
    return (uint8_t)((minutes / 60U) % 24U);
}

static void update_backdrop(lv_obj_t *page, lv_obj_t *glow_a, lv_obj_t *glow_b)
{
    ui_theme_t theme = current_theme();

    if (page != NULL) {
        lv_obj_set_style_bg_color(page, lv_color_hex(theme.bg_top), 0);
        /*
         * WS63 全功能网关运行时堆比较紧。实测设置页切入后 LVGL 的渐变缓存
         * 分配路径偶发 NMI，因此页面底色改为纯色，保留 glow 装饰即可。
         */
        lv_obj_set_style_bg_grad_dir(page, LV_GRAD_DIR_NONE, 0);
        lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    }

    if (glow_a != NULL) {
        lv_obj_set_style_bg_color(glow_a, lv_color_hex(theme.glow_a), 0);
        lv_obj_set_style_bg_opa(glow_a, LV_OPA_20, 0);
    }
    if (glow_b != NULL) {
        lv_obj_set_style_bg_color(glow_b, lv_color_hex(theme.glow_b), 0);
        lv_obj_set_style_bg_opa(glow_b, 16, 0);
    }
}

static void add_backdrop(lv_obj_t *page, gateway_page_id_t page_id)
{
    lv_obj_t *glow_a;
    lv_obj_t *glow_b;
    lv_obj_t *line_top;
    lv_obj_t *line_bottom;

    glow_a = create_base_obj(page);
    lv_obj_add_flag(glow_a, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_size(glow_a, 138, 96);
    lv_obj_align(glow_a, LV_ALIGN_TOP_LEFT, -18, -14);
    lv_obj_set_style_radius(glow_a, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(glow_a, 0, 0);

    glow_b = create_base_obj(page);
    lv_obj_add_flag(glow_b, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_size(glow_b, 130, 90);
    lv_obj_align(glow_b, LV_ALIGN_BOTTOM_RIGHT, 20, 18);
    lv_obj_set_style_radius(glow_b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(glow_b, 0, 0);

    line_top = create_base_obj(page);
    lv_obj_add_flag(line_top, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_size(line_top, UI_SCREEN_W - 24, 1);
    lv_obj_align(line_top, LV_ALIGN_TOP_MID, 0, 2);
    lv_obj_set_style_bg_color(line_top, lv_color_hex(0x22344A), 0);
    lv_obj_set_style_bg_opa(line_top, LV_OPA_50, 0);

    line_bottom = create_base_obj(page);
    lv_obj_add_flag(line_bottom, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_size(line_bottom, UI_SCREEN_W - 40, 1);
    lv_obj_align(line_bottom, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_obj_set_style_bg_color(line_bottom, lv_color_hex(0x182736), 0);
    lv_obj_set_style_bg_opa(line_bottom, LV_OPA_40, 0);

    g_page_glow_a[page_id] = glow_a;
    g_page_glow_b[page_id] = glow_b;
    update_backdrop(page, glow_a, glow_b);
}

static lv_obj_t *create_page_root(gateway_page_id_t page_id)
{
    lv_obj_t *page = create_base_obj(g_root);
    if (page == NULL) {
        return NULL;
    }

    lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
    lv_obj_align(page, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_scrollbar_mode(page, LV_SCROLLBAR_MODE_OFF);
    allow_bubble(page);
    lv_obj_add_event_cb(page, root_press_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(page, root_release_event_cb, LV_EVENT_RELEASED, NULL);
    if (page_id == GATEWAY_PAGE_PERIPHERALS) {
        /*
         * The settings page used to trigger an LVGL radius-mask NMI after it
         * was created. Keep this page on a plain background until we can
         * reintroduce decoration one block at a time on hardware.
         */
        lv_obj_set_style_bg_color(page, lv_color_hex(current_theme().bg_top), 0);
        lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
        g_page_glow_a[page_id] = NULL;
        g_page_glow_b[page_id] = NULL;
    } else {
        add_backdrop(page, page_id);
    }
    return page;
}

static lv_obj_t *create_back_button(lv_obj_t *parent)
{
    lv_obj_t *btn = create_panel(parent, 28, 28);
    lv_obj_t *label;

    if (btn == NULL) {
        return NULL;
    }
    label = create_label(btn, "<", C_BLUE, FONT_BODY);

    lv_obj_align(btn, LV_ALIGN_TOP_LEFT, UI_SIDE_PAD, 10);
    if (label != NULL) {
        lv_obj_center(label);
    }
    make_clickable(btn);
    return btn;
}

static lv_obj_t *create_subpage_title(lv_obj_t *parent)
{
    lv_obj_t *title = create_label(parent, "", C_WHITE, FONT_TITLE);

    if (title != NULL) {
        lv_obj_align(title, LV_ALIGN_TOP_LEFT, UI_SIDE_PAD + 36, 13);
    }
    return title;
}

static lv_obj_t *create_subpage_scroll(lv_obj_t *parent)
{
    lv_obj_t *content = create_base_obj(parent);
    if (content == NULL) {
        return NULL;
    }

    lv_obj_set_size(content, UI_PANEL_W, UI_SCREEN_H - 54);
    lv_obj_align(content, LV_ALIGN_TOP_MID, 0, 46);
    lv_obj_add_flag(content, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content, UI_CARD_GAP, 0);
    lv_obj_set_style_pad_bottom(content, 12, 0);
    allow_bubble(content);
    lv_obj_add_event_cb(content, root_press_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(content, root_release_event_cb, LV_EVENT_RELEASED, NULL);
    return content;
}

static void set_overlay_visible(lv_obj_t *overlay, bool visible)
{
    if (overlay == NULL) {
        return;
    }
    if (visible) {
        lv_obj_clear_flag(overlay, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(overlay);
    } else {
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
    }
}

static void refresh_visibility(void)
{
    lv_obj_t *active_page = page_from_id(g_current_page);

    if (g_page_home != NULL) {
        lv_obj_add_flag(g_page_home, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_page_scene != NULL) {
        lv_obj_add_flag(g_page_scene, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_page_lighting != NULL) {
        lv_obj_add_flag(g_page_lighting, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_page_environment != NULL) {
        lv_obj_add_flag(g_page_environment, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_page_appliance != NULL) {
        lv_obj_add_flag(g_page_appliance, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_page_security != NULL) {
        lv_obj_add_flag(g_page_security, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_page_heart != NULL) {
        lv_obj_add_flag(g_page_heart, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_page_settings != NULL) {
        lv_obj_add_flag(g_page_settings, LV_OBJ_FLAG_HIDDEN);
    }

    if (active_page != NULL) {
        lv_obj_clear_flag(active_page, LV_OBJ_FLAG_HIDDEN);
    }

    set_overlay_visible(g_status_overlay, g_status_overlay_visible);
    set_overlay_visible(g_notif_overlay, g_notif_overlay_visible);
}

static void close_overlays(void)
{
    g_status_overlay_visible = false;
    g_notif_overlay_visible = false;
    refresh_visibility();
}

static void open_status_overlay(void)
{
    g_notif_overlay_visible = false;
    g_status_overlay_visible = true;
    refresh_status_overlay();
    refresh_visibility();
}

static void open_notif_overlay(void)
{
    g_status_overlay_visible = false;
    g_notif_overlay_visible = true;
    refresh_notifications();
    refresh_visibility();
}

static void destroy_dynamic_page(gateway_page_id_t page_id)
{
    gateway_page_id_t id = normalize_page(page_id);
    lv_obj_t **page_ptr = NULL;

    switch (id) {
        case GATEWAY_PAGE_SCENE:
            page_ptr = &g_page_scene;
            break;
        case GATEWAY_PAGE_LIGHTING:
            page_ptr = &g_page_lighting;
            break;
        case GATEWAY_PAGE_ENVIRONMENT:
            page_ptr = &g_page_environment;
            break;
        case GATEWAY_PAGE_APPLIANCE:
            page_ptr = &g_page_appliance;
            break;
        case GATEWAY_PAGE_SECURITY:
            page_ptr = &g_page_security;
            break;
        case GATEWAY_PAGE_HEART_RATE:
            page_ptr = &g_page_heart;
            break;
        case GATEWAY_PAGE_PERIPHERALS:
            page_ptr = &g_page_settings;
            break;
        case GATEWAY_PAGE_HOME:
        default:
            return;
    }

    if (*page_ptr != NULL) {
        lv_obj_delete(*page_ptr);
        *page_ptr = NULL;
    }

    g_page_glow_a[id] = NULL;
    g_page_glow_b[id] = NULL;
}

static void destroy_dynamic_pages_except(gateway_page_id_t keep_page)
{
    gateway_page_id_t keep = normalize_page(keep_page);

    if (keep != GATEWAY_PAGE_LIGHTING) {
        destroy_dynamic_page(GATEWAY_PAGE_LIGHTING);
    }
    if (keep != GATEWAY_PAGE_SCENE) {
        destroy_dynamic_page(GATEWAY_PAGE_SCENE);
    }
    if (keep != GATEWAY_PAGE_ENVIRONMENT) {
        destroy_dynamic_page(GATEWAY_PAGE_ENVIRONMENT);
    }
    if (keep != GATEWAY_PAGE_APPLIANCE) {
        destroy_dynamic_page(GATEWAY_PAGE_APPLIANCE);
    }
    if (keep != GATEWAY_PAGE_SECURITY) {
        destroy_dynamic_page(GATEWAY_PAGE_SECURITY);
    }
    if (keep != GATEWAY_PAGE_HEART_RATE) {
        destroy_dynamic_page(GATEWAY_PAGE_HEART_RATE);
    }
    if (keep != GATEWAY_PAGE_PERIPHERALS) {
        destroy_dynamic_page(GATEWAY_PAGE_PERIPHERALS);
    }
    (void)keep;
}

static bool page_is_complete(gateway_page_id_t page_id)
{
    switch (normalize_page(page_id)) {
        case GATEWAY_PAGE_SCENE:
            return g_page_scene != NULL;
        case GATEWAY_PAGE_LIGHTING:
            if (g_page_lighting == NULL || g_light_title == NULL || g_light_status == NULL ||
                g_light_cards[0] == NULL || g_light_cards[1] == NULL ||
                g_light_card_name[0] == NULL || g_light_card_name[1] == NULL ||
                g_light_card_state[0] == NULL || g_light_card_state[1] == NULL ||
                g_light_slider_brightness == NULL || g_light_slider_cct == NULL ||
                g_light_brightness_label == NULL || g_light_cct_label == NULL ||
                g_light_brightness_value == NULL || g_light_cct_value == NULL ||
                g_light_rgb_title == NULL || g_light_rgb_status == NULL ||
                g_light_rgb_power_btn == NULL || g_light_rgb_power_text == NULL ||
                g_light_rgb_color_title == NULL || g_light_rgb_effect_title == NULL ||
                g_light_rgb_color_wheel == NULL || g_light_rgb_color_preview == NULL) {
                return false;
            }
            for (uint32_t i = 0; i < UI_RGB_EFFECT_COUNT; i++) {
                if (g_light_rgb_effect_btn[i] == NULL || g_light_rgb_effect_text[i] == NULL) {
                    return false;
                }
            }
            return true;
        case GATEWAY_PAGE_ENVIRONMENT:
            return g_page_environment != NULL;
        case GATEWAY_PAGE_APPLIANCE:
            return g_page_appliance != NULL;
        case GATEWAY_PAGE_SECURITY:
            return g_page_security != NULL;
        case GATEWAY_PAGE_HEART_RATE:
            return g_page_heart != NULL;
        case GATEWAY_PAGE_PERIPHERALS:
            return g_page_settings != NULL;
        case GATEWAY_PAGE_HOME:
        default:
            return g_page_home != NULL;
    }
}

static void ensure_page_created(gateway_page_id_t page_id)
{
    switch (normalize_page(page_id)) {
        case GATEWAY_PAGE_SCENE:
            if (g_page_scene == NULL) {
                create_scene_page();
            }
            break;
        case GATEWAY_PAGE_LIGHTING:
            if (g_page_lighting == NULL) {
                create_lighting_page();
            }
            break;
        case GATEWAY_PAGE_ENVIRONMENT:
            if (g_page_environment == NULL) {
                create_environment_page();
            }
            break;
        case GATEWAY_PAGE_APPLIANCE:
            if (g_page_appliance == NULL) {
                create_appliance_page();
            }
            break;
        case GATEWAY_PAGE_SECURITY:
            if (g_page_security == NULL) {
                create_security_page();
            }
            break;
        case GATEWAY_PAGE_HEART_RATE:
            if (g_page_heart == NULL) {
                create_heart_page();
            }
            break;
        case GATEWAY_PAGE_PERIPHERALS:
            if (g_page_settings == NULL) {
                create_settings_page();
            }
            break;
        case GATEWAY_PAGE_HOME:
        default:
            break;
    }
}

static void show_page_internal(gateway_page_id_t page_id)
{
    gateway_page_id_t target = normalize_page(page_id);

    g_status_overlay_visible = false;
    g_notif_overlay_visible = false;

    if (target == GATEWAY_PAGE_HOME) {
        destroy_dynamic_pages_except(GATEWAY_PAGE_HOME);
        g_current_page = GATEWAY_PAGE_HOME;
    } else {
        destroy_dynamic_pages_except(target);
        ensure_page_created(target);
        g_current_page = page_is_complete(target) ? target : GATEWAY_PAGE_HOME;
    }
    refresh_visible();
}

static void root_gesture_event_cb(lv_event_t *e)
{
    lv_indev_t *indev;
    lv_obj_t *scroll_obj;
    lv_dir_t dir;
    lv_point_t point = { 0, 0 };
    bool at_home_top;
    bool at_home_bottom;

    (void)e;
    indev = lv_indev_active();
    if (indev == NULL) {
        return;
    }

    dir = lv_indev_get_gesture_dir(indev);
    lv_indev_get_point(indev, &point);
    scroll_obj = lv_indev_get_scroll_obj(indev);
    if (g_status_overlay_visible) {
        if (dir == LV_DIR_TOP || dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) {
            g_status_overlay_visible = false;
            refresh_visibility();
        }
        return;
    }
    if (g_notif_overlay_visible) {
        if (dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) {
            g_notif_overlay_visible = false;
            refresh_visibility();
        } else if (dir == LV_DIR_BOTTOM) {
            if (scroll_obj == NULL || scroll_obj != g_notif_list || lv_obj_get_scroll_top(g_notif_list) <= 0) {
                g_notif_overlay_visible = false;
                refresh_visibility();
            }
        }
        return;
    }

    if (g_current_page == GATEWAY_PAGE_HOME) {
        if (dir == LV_DIR_LEFT) {
            g_home_view = HOME_VIEW_DASHBOARD;
            refresh_home();
            refresh_visibility();
            return;
        }
        if (dir == LV_DIR_RIGHT && g_home_view == HOME_VIEW_DASHBOARD) {
            g_home_view = HOME_VIEW_MENU;
            refresh_home();
            refresh_visibility();
            return;
        }
        at_home_top = (g_home_view == HOME_VIEW_DASHBOARD) ||
            (g_home_list == NULL) || (lv_obj_get_scroll_top(g_home_list) <= 0);
        at_home_bottom = (g_home_view == HOME_VIEW_DASHBOARD) ||
            (g_home_list == NULL) || (lv_obj_get_scroll_bottom(g_home_list) <= 0);
        if (dir == LV_DIR_BOTTOM) {
            if (point.y <= UI_EDGE_GESTURE_ZONE || scroll_obj == NULL || scroll_obj != g_home_list || at_home_top) {
                open_status_overlay();
            }
        } else if (dir == LV_DIR_TOP) {
            if (point.y >= (UI_SCREEN_H - UI_EDGE_GESTURE_ZONE) ||
                scroll_obj == NULL || scroll_obj != g_home_list || at_home_bottom) {
                open_notif_overlay();
            }
        }
        return;
    }

    if (dir == LV_DIR_RIGHT) {
        show_page_internal(GATEWAY_PAGE_HOME);
    }
}

static void root_press_event_cb(lv_event_t *e)
{
    lv_indev_t *indev;

    (void)e;
    indev = lv_indev_active();
    if (indev == NULL) {
        g_pointer_down = false;
        return;
    }

    lv_indev_get_point(indev, &g_press_point);
    g_pointer_down = true;
}

static void root_release_event_cb(lv_event_t *e)
{
    int32_t dx;
    int32_t dy;

    (void)e;
    if (!g_pointer_down) {
        return;
    }
    g_pointer_down = false;

    {
        lv_indev_t *indev = lv_indev_active();
        if (indev == NULL) {
            return;
        }
        lv_indev_get_point(indev, &g_release_point);
    }

    dx = g_release_point.x - g_press_point.x;
    dy = g_release_point.y - g_press_point.y;

    if (g_status_overlay_visible) {
        if ((-dy) >= UI_OVERLAY_SWIPE_THRESHOLD || dx >= UI_OVERLAY_SWIPE_THRESHOLD) {
            close_overlays();
        }
        return;
    }

    if (g_notif_overlay_visible) {
        if (dy >= UI_OVERLAY_SWIPE_THRESHOLD || dx >= UI_OVERLAY_SWIPE_THRESHOLD) {
            close_overlays();
        }
        return;
    }

    if (g_current_page == GATEWAY_PAGE_HOME) {
        if ((-dx) >= UI_OVERLAY_SWIPE_THRESHOLD && (-dx) > (dy >= 0 ? dy : -dy)) {
            g_home_view = HOME_VIEW_DASHBOARD;
            refresh_home();
            refresh_visibility();
            return;
        }
        if (dx >= UI_OVERLAY_SWIPE_THRESHOLD && dx > (dy >= 0 ? dy : -dy) &&
            g_home_view == HOME_VIEW_DASHBOARD) {
            g_home_view = HOME_VIEW_MENU;
            refresh_home();
            refresh_visibility();
            return;
        }
        if (g_press_point.y <= UI_EDGE_GESTURE_ZONE && dy >= UI_OVERLAY_SWIPE_THRESHOLD) {
            open_status_overlay();
            return;
        }
        if (g_press_point.y >= (UI_SCREEN_H - UI_EDGE_GESTURE_ZONE) && (-dy) >= UI_OVERLAY_SWIPE_THRESHOLD) {
            open_notif_overlay();
            return;
        }
    } else {
        if (dx >= UI_OVERLAY_SWIPE_THRESHOLD && dx > 0 && (dx > (dy >= 0 ? dy : -dy))) {
            show_page_internal(GATEWAY_PAGE_HOME);
        }
    }
}

static void home_card_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    show_page_internal((gateway_page_id_t)(uintptr_t)lv_event_get_user_data(e));
}

static void scene_card_event_cb(lv_event_t *e)
{
    uint8_t scene_id;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    scene_id = (uint8_t)((uintptr_t)lv_event_get_user_data(e) + 1U);
    emit_ui_event(GATEWAY_UI_EVENT_SCENE_EXEC, scene_id, 0U, true);
    refresh_all();
}

static void back_btn_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    show_page_internal(GATEWAY_PAGE_HOME);
}

static void overlay_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    close_overlays();
}

static void theme_dot_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    g_theme = (ui_theme_id_t)(uintptr_t)lv_event_get_user_data(e);
    refresh_all();
}

static void language_event_cb(lv_event_t *e)
{
    uintptr_t lang_id;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    lang_id = (uintptr_t)lv_event_get_user_data(e);
    g_lang_cn = (lang_id == 1U);
    refresh_all();
}

static void light_card_event_cb(lv_event_t *e)
{
    uintptr_t idx;
    bool on;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    idx = (uintptr_t)lv_event_get_user_data(e);
    if (idx == 0U) {
        g_light_main_on = !g_light_main_on;
        g_state.light_on = g_light_main_on;
        on = g_light_main_on;
        emit_ui_event(GATEWAY_UI_EVENT_LIGHT_POWER, (uint8_t)idx, 0U, on);
    } else {
        g_state.light_rgb_on = !g_state.light_rgb_on;
        on = g_state.light_rgb_on;
        emit_ui_event(GATEWAY_UI_EVENT_NODE_RGB_TOGGLE, 0U, g_state.light_rgb_brightness, on);
    }
    refresh_all();
}

static void light_rgb_power_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    g_state.light_rgb_on = !g_state.light_rgb_on;
    emit_ui_event(GATEWAY_UI_EVENT_NODE_RGB_TOGGLE, 0U, g_state.light_rgb_brightness, g_state.light_rgb_on);
    refresh_all();
}

static void light_rgb_wheel_event_cb(lv_event_t *e)
{
    lv_event_code_t code;
    lv_indev_t *indev;
    lv_point_t point;
    uint32_t now_ms;
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_PRESSING) {
        return;
    }
    now_ms = gateway_latency_now_ms();
    if (code == LV_EVENT_PRESSING && (uint32_t)(now_ms - g_light_rgb_wheel_last_send_ms) < 160U) {
        return;
    }

    indev = lv_indev_active();
    if (indev == NULL) {
        return;
    }
    lv_indev_get_point(indev, &point);
    if (!ui_rgb_wheel_point_to_color(&point, &r, &g, &b)) {
        return;
    }

    g_light_rgb_wheel_last_send_ms = now_ms;
    g_state.light_rgb_on = true;
    g_state.light_rgb_effect = 0;
    g_state.light_rgb_r = r;
    g_state.light_rgb_g = g;
    g_state.light_rgb_b = b;
    emit_ui_rgb_custom_event(r, g, b);
    refresh_all();
}

static void light_rgb_effect_event_cb(lv_event_t *e)
{
    uint8_t effect;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    effect = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    g_state.light_rgb_on = true;
    g_state.light_rgb_effect = effect;
    emit_ui_event(GATEWAY_UI_EVENT_NODE_RGB_EFFECT, effect, g_state.light_rgb_brightness, true);
    refresh_all();
}

static void relay_card_event_cb(lv_event_t *e)
{
    uint8_t relay_index;
    bool on;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    relay_index = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    g_state.appliance_relay_mask ^= (uint8_t)(1U << relay_index);
    on = ((g_state.appliance_relay_mask & (uint8_t)(1U << relay_index)) != 0U);
    emit_ui_event(GATEWAY_UI_EVENT_RELAY_TOGGLE, relay_index, 0U, on);
    refresh_all();
}

static void settings_action_event_cb(lv_event_t *e)
{
    uint8_t index;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    index = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (!g_state.peripheral_test_enabled && index < 6U) {
        g_state.status_text = lang_text("Peripheral test disabled", "外设测试未启用");
        refresh_all();
        return;
    }
    switch (index) {
        case 0:
            emit_ui_event(GATEWAY_UI_EVENT_SD_PROBE, 0U, 0U, true);
            break;
        case 1:
            emit_ui_event(GATEWAY_UI_EVENT_SD_FATFS_TEST, 0U, 0U, true);
            break;
        case 2:
            emit_ui_event(GATEWAY_UI_EVENT_SD_FATFS_LIST, 0U, 0U, true);
            break;
        case 3:
            emit_ui_event(GATEWAY_UI_EVENT_GESTURE_READ, 0U, 0U, true);
            break;
        case 4:
            emit_ui_event(GATEWAY_UI_EVENT_AUDIO_TEST, 0U, 0U, true);
            break;
        case 5:
            emit_ui_event(GATEWAY_UI_EVENT_BUZZER_TEST, 0U, 0U, true);
            break;
        case 6:
            emit_ui_event(GATEWAY_UI_EVENT_TRICOLOR_TEST, 0U, 0U, true);
            break;
        case 7:
            g_state.gesture_auto_enabled = !g_state.gesture_auto_enabled;
            emit_ui_event(GATEWAY_UI_EVENT_GESTURE_AUTO_TOGGLE, 0U, 0U, g_state.gesture_auto_enabled);
            break;
        case 8:
            emit_ui_event(GATEWAY_UI_EVENT_THEME_SD_APPLY, 0U, 0U, true);
            break;
        case 9:
            emit_ui_event(GATEWAY_UI_EVENT_VOICE_TEST, 0U, 0U, true);
            break;
        default:
            break;
    }
    refresh_all();
}

static void ir_learn_event_cb(lv_event_t *e)
{
    uint8_t slot;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    slot = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    g_state.appliance_ir_learning = true;
    g_state.appliance_ir_active_slot = slot;
    emit_ui_event(GATEWAY_UI_EVENT_IR_START_LEARN, slot, 0U, true);
    refresh_all();
}

static void ir_send_event_cb(lv_event_t *e)
{
    uint8_t slot;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    slot = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    g_state.appliance_ir_active_slot = slot;
    emit_ui_event(GATEWAY_UI_EVENT_IR_SEND_DEMO, slot, 0U, true);
    refresh_all();
}

static void rs485_test_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    g_state.status_text = "RS485 test sent";
    emit_ui_event(GATEWAY_UI_EVENT_RS485_TEST, 0U, 0U, true);
    refresh_all();
}

static void slider_event_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    lv_event_code_t code = lv_event_get_code(e);
    int32_t value;
    ui_slider_id_t slider_id;
    bool commit;
    bool send_now;
    static uint32_t last_send_ms[3] = {0, 0, 0};
    uint32_t now;

    if (code != LV_EVENT_VALUE_CHANGED && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) {
        return;
    }

    slider_id = (ui_slider_id_t)(uintptr_t)lv_event_get_user_data(e);
    if ((uint32_t)slider_id >= (sizeof(last_send_ms) / sizeof(last_send_ms[0]))) {
        return;
    }
    value = lv_slider_get_value(slider);
    commit = (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST);
    now = lv_tick_get();
    send_now = commit || (last_send_ms[(uint32_t)slider_id] == 0U) ||
        ((uint32_t)(now - last_send_ms[(uint32_t)slider_id]) >= 120U);

    switch (slider_id) {
        case SLIDER_LIGHT_BRIGHTNESS:
            g_state.light_brightness = (uint16_t)value;
            if (send_now) {
                emit_ui_event(GATEWAY_UI_EVENT_LIGHT_BRIGHTNESS, 0U, (uint16_t)value, true);
                last_send_ms[(uint32_t)slider_id] = now;
            }
            break;
        case SLIDER_LIGHT_CCT:
            g_state.light_cct_percent = (uint8_t)value;
            if (send_now) {
                emit_ui_event(GATEWAY_UI_EVENT_LIGHT_CCT, 0U, (uint16_t)value, true);
                last_send_ms[(uint32_t)slider_id] = now;
            }
            break;
        case SLIDER_DISPLAY_BRIGHTNESS:
            g_cfg_display_brightness = (uint8_t)value;
            if (send_now) {
                emit_ui_event(GATEWAY_UI_EVENT_DISPLAY_BRIGHTNESS, 0U, (uint16_t)value, true);
                last_send_ms[(uint32_t)slider_id] = now;
            }
            break;
        default:
            break;
    }
    refresh_all();
}

static void create_home_page(void)
{
    uint32_t i;

    g_page_home = create_page_root(GATEWAY_PAGE_HOME);
    if (g_page_home == NULL) {
        return;
    }

    {
        lv_obj_t *dot_row = create_base_obj(g_page_home);
        lv_obj_set_size(dot_row, UI_PANEL_W, 12);
        lv_obj_align(dot_row, LV_ALIGN_TOP_MID, 20, 8);
        lv_obj_set_flex_flow(dot_row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(dot_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(dot_row, 10, 0);

        for (i = 0; i < 4; i++) {
            lv_obj_t *grp = create_base_obj(dot_row);
            lv_obj_set_size(grp, LV_SIZE_CONTENT, 10);
            lv_obj_set_flex_flow(grp, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(grp, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(grp, 4, 0);

            g_home_dots[i] = create_base_obj(grp);
            lv_obj_set_size(g_home_dots[i], 5, 5);
            lv_obj_set_style_radius(g_home_dots[i], LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(g_home_dots[i], LV_OPA_COVER, 0);

            g_home_dot_text[i] = create_label(grp, "", C_DIM, FONT_CAPTION);
        }
    }

    g_home_greeting = create_label(g_page_home, "", C_WHITE, FONT_TITLE);
    lv_obj_align(g_home_greeting, LV_ALIGN_TOP_LEFT, UI_SIDE_PAD, 22);

    g_home_subtitle = create_label(g_page_home, "", C_DIM, FONT_BODY);
    lv_obj_align(g_home_subtitle, LV_ALIGN_TOP_LEFT, UI_SIDE_PAD, 46);

    g_home_list = create_base_obj(g_page_home);
    lv_obj_set_size(g_home_list, UI_PANEL_W, UI_SCREEN_H - 78);
    lv_obj_align(g_home_list, LV_ALIGN_TOP_MID, 0, 72);
    lv_obj_add_flag(g_home_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(g_home_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_home_list, UI_CARD_GAP, 0);
    lv_obj_set_style_pad_bottom(g_home_list, 12, 0);
    lv_obj_set_scroll_dir(g_home_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_home_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_y(g_home_list, LV_SCROLL_SNAP_NONE);
    allow_bubble(g_home_list);
    lv_obj_add_event_cb(g_home_list, root_press_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_home_list, root_release_event_cb, LV_EVENT_RELEASED, NULL);

    for (i = 0; i < UI_MENU_COUNT; i++) {
        lv_obj_t *card = create_panel(g_home_list, UI_PANEL_W, UI_MENU_CARD_H);
        lv_obj_t *icon_box = create_panel(card, 36, 36);
        lv_obj_t *icon_label = create_label(icon_box, g_menu_items[i].icon, C_WHITE, FONT_BODY);
        lv_obj_t *arrow = create_label(card, ">", C_DIM2, FONT_BODY);

        g_home_menu_card[i] = card;
        lv_obj_add_event_cb(card, home_card_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)g_menu_items[i].page_id);
        make_clickable(card);

        lv_obj_align(icon_box, LV_ALIGN_LEFT_MID, 10, 0);
        lv_obj_set_style_bg_color(icon_box, lv_color_hex(g_menu_items[i].icon_color), 0);
        lv_obj_set_style_border_width(icon_box, 0, 0);
        lv_obj_center(icon_label);

        g_home_menu_name[i] = create_label(card, "", C_TEXT, FONT_BODY);
        lv_obj_align(g_home_menu_name[i], LV_ALIGN_TOP_LEFT, 58, 10);

        g_home_menu_desc[i] = create_label(card, "", C_DIM, FONT_CAPTION);
        lv_obj_align(g_home_menu_desc[i], LV_ALIGN_TOP_LEFT, 58, 28);

        lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, -10, 0);
    }

    g_home_dashboard = create_base_obj(g_page_home);
    lv_obj_set_size(g_home_dashboard, UI_PANEL_W, UI_SCREEN_H - 32);
    lv_obj_align(g_home_dashboard, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_add_flag(g_home_dashboard, LV_OBJ_FLAG_HIDDEN);
    allow_bubble(g_home_dashboard);

    g_dash_time = create_label(g_home_dashboard, "--:--", C_WHITE, FONT_NUMERIC);
    lv_obj_align(g_dash_time, LV_ALIGN_TOP_LEFT, 0, 0);

    for (i = 0; i < 4; i++) {
        g_dash_status_row[i] = create_base_obj(g_home_dashboard);
        lv_obj_set_size(g_dash_status_row[i], 48, 16);
        lv_obj_align(g_dash_status_row[i], LV_ALIGN_TOP_LEFT, 72 + (int32_t)(i % 2U) * 54,
            (int32_t)(i / 2U) * 18);
        lv_obj_set_flex_flow(g_dash_status_row[i], LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(g_dash_status_row[i], LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(g_dash_status_row[i], 4, 0);

        g_dash_status_dot[i] = create_base_obj(g_dash_status_row[i]);
        lv_obj_set_size(g_dash_status_dot[i], 6, 6);
        lv_obj_set_style_radius(g_dash_status_dot[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(g_dash_status_dot[i], LV_OPA_COVER, 0);

        g_dash_status_label[i] = create_label(g_dash_status_row[i], "", C_DIM, FONT_CAPTION);
    }

    g_dash_card = create_panel(g_home_dashboard, UI_PANEL_W, 116);
    lv_obj_align(g_dash_card, LV_ALIGN_TOP_MID, 0, 42);
    lv_obj_set_style_bg_color(g_dash_card, lv_color_hex(C_PANEL_ALT), 0);

    g_dash_card_title = create_label(g_dash_card, "", C_DIM, FONT_BODY);
    lv_obj_align(g_dash_card_title, LV_ALIGN_TOP_LEFT, 12, 10);
    for (i = 0; i < 3; i++) {
        lv_obj_t *track = create_base_obj(g_dash_card);
        lv_obj_set_size(track, 96, 5);
        lv_obj_align(track, LV_ALIGN_TOP_LEFT, 12, 42 + (int32_t)i * 24);
        lv_obj_set_style_bg_color(track, lv_color_hex(C_LINE), 0);
        lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(track, LV_RADIUS_CIRCLE, 0);

        g_dash_card_bar[i] = create_base_obj(track);
        lv_obj_set_size(g_dash_card_bar[i], 8, 5);
        lv_obj_align(g_dash_card_bar[i], LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_set_style_bg_color(g_dash_card_bar[i], lv_color_hex(C_GREEN), 0);
        lv_obj_set_style_bg_opa(g_dash_card_bar[i], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(g_dash_card_bar[i], LV_RADIUS_CIRCLE, 0);

        g_dash_card_value[i] = create_label(g_dash_card, "", C_TEXT, FONT_CAPTION);
        lv_obj_align(g_dash_card_value[i], LV_ALIGN_TOP_LEFT, 116, 34 + (int32_t)i * 24);
    }
    for (i = 0; i < 5; i++) {
        g_dash_card_anim[i] = create_base_obj(g_dash_card);
        lv_obj_set_size(g_dash_card_anim[i], 5, 5);
        lv_obj_align(g_dash_card_anim[i], LV_ALIGN_BOTTOM_RIGHT, -14 - (int32_t)i * 10, -12);
        lv_obj_set_style_radius(g_dash_card_anim[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(g_dash_card_anim[i], LV_OPA_COVER, 0);
    }

    for (i = 0; i < 4; i++) {
        g_dash_bottom_card[i] = create_panel(g_home_dashboard, UI_HALF_W, 44);
        lv_obj_align(g_dash_bottom_card[i], LV_ALIGN_TOP_LEFT,
            (int32_t)(i % 2U) * (UI_HALF_W + UI_CARD_GAP), 168 + (int32_t)(i / 2U) * 52);
        g_dash_bottom_title[i] = create_label(g_dash_bottom_card[i], "", C_DIM, FONT_CAPTION);
        lv_obj_align(g_dash_bottom_title[i], LV_ALIGN_TOP_LEFT, 9, 7);
        g_dash_bottom_value[i] = create_label(g_dash_bottom_card[i], "", C_TEXT, FONT_CAPTION);
        lv_obj_align(g_dash_bottom_value[i], LV_ALIGN_TOP_LEFT, 9, 24);
    }

    g_dash_page_hint = create_label(g_home_dashboard, "", C_DIM2, FONT_HINT);
    lv_obj_align(g_dash_page_hint, LV_ALIGN_BOTTOM_MID, 0, 0);
    if (g_dash_page_hint != NULL) {
        lv_obj_add_flag(g_dash_page_hint, LV_OBJ_FLAG_HIDDEN);
    }

    g_home_hint = create_label(g_page_home, "", C_DIM2, FONT_HINT);
    if (g_home_hint != NULL) {
        lv_obj_add_flag(g_home_hint, LV_OBJ_FLAG_HIDDEN);
    }
}

static void create_status_overlay(void)
{
    uint32_t i;

    g_status_overlay = create_base_obj(g_root);
    if (g_status_overlay == NULL) {
        return;
    }
    lv_obj_set_size(g_status_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_align(g_status_overlay, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_bg_color(g_status_overlay, lv_color_hex(C_BLACK), 0);
    lv_obj_set_style_bg_opa(g_status_overlay, 235, 0);
    lv_obj_add_event_cb(g_status_overlay, overlay_event_cb, LV_EVENT_CLICKED, NULL);
    make_clickable(g_status_overlay);
    lv_obj_add_flag(g_status_overlay, LV_OBJ_FLAG_HIDDEN);

    g_status_time = create_label(g_status_overlay, "21:42", C_WHITE, FONT_NUMERIC);
    lv_obj_align(g_status_time, LV_ALIGN_TOP_MID, 0, 46);
    lv_obj_set_style_text_font(g_status_time, &lv_font_montserrat_24, 0);

    g_status_date = create_label(g_status_overlay, "", C_DIM, FONT_BODY);
    lv_obj_align(g_status_date, LV_ALIGN_TOP_MID, 0, 76);

    {
        lv_obj_t *grid = create_base_obj(g_status_overlay);
        lv_obj_set_size(grid, UI_PANEL_W, 144);
        lv_obj_align(grid, LV_ALIGN_TOP_MID, 0, 104);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_column(grid, UI_CARD_GAP, 0);
        lv_obj_set_style_pad_row(grid, UI_CARD_GAP, 0);

        for (i = 0; i < 4; i++) {
            lv_obj_t *item = create_panel(grid, UI_HALF_W, UI_STATUS_GRID_H);
            lv_obj_t *row = create_base_obj(item);

            lv_obj_align(item, LV_ALIGN_TOP_LEFT, 0, 0);
            lv_obj_set_style_bg_color(item, lv_color_hex(C_PANEL_SOFT), 0);
            lv_obj_set_style_radius(item, 8, 0);
            allow_bubble(item);

            lv_obj_set_size(row, UI_HALF_W - 18, 10);
            lv_obj_align(row, LV_ALIGN_TOP_LEFT, 9, 10);
            lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(row, 4, 0);

            g_status_dot[i] = create_base_obj(row);
            lv_obj_set_size(g_status_dot[i], 6, 6);
            lv_obj_set_style_radius(g_status_dot[i], LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(g_status_dot[i], LV_OPA_COVER, 0);

            g_status_name[i] = create_label(row, "", C_DIM, FONT_CAPTION);
            g_status_value[i] = create_label(item, "", C_WHITE, FONT_BODY);
            lv_obj_align(g_status_value[i], LV_ALIGN_TOP_LEFT, 9, 30);
        }
    }

    g_status_hint = create_label(g_status_overlay, "", C_DIM2, FONT_HINT);
    if (g_status_hint != NULL) {
        lv_obj_add_flag(g_status_hint, LV_OBJ_FLAG_HIDDEN);
    }
}

static void create_notif_overlay(void)
{
    uint32_t i;

    g_notif_overlay = create_base_obj(g_root);
    if (g_notif_overlay == NULL) {
        return;
    }
    lv_obj_set_size(g_notif_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_align(g_notif_overlay, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_bg_color(g_notif_overlay, lv_color_hex(C_BLACK), 0);
    lv_obj_set_style_bg_opa(g_notif_overlay, 232, 0);
    lv_obj_add_event_cb(g_notif_overlay, overlay_event_cb, LV_EVENT_CLICKED, NULL);
    make_clickable(g_notif_overlay);
    lv_obj_add_flag(g_notif_overlay, LV_OBJ_FLAG_HIDDEN);

    g_notif_title = create_label(g_notif_overlay, "", C_DIM, FONT_BODY);
    lv_obj_align(g_notif_title, LV_ALIGN_TOP_LEFT, UI_OVERLAY_PAD, 20);

    {
        g_notif_list = create_base_obj(g_notif_overlay);
        lv_obj_set_size(g_notif_list, UI_PANEL_W, UI_SCREEN_H - 70);
        lv_obj_align(g_notif_list, LV_ALIGN_TOP_MID, 0, 44);
        lv_obj_add_flag(g_notif_list, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(g_notif_list, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(g_notif_list, UI_CARD_GAP, 0);
        lv_obj_set_style_pad_bottom(g_notif_list, 12, 0);
        lv_obj_set_scroll_dir(g_notif_list, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(g_notif_list, LV_SCROLLBAR_MODE_OFF);
        allow_bubble(g_notif_list);

        for (i = 0; i < UI_NOTIF_COUNT; i++) {
            lv_obj_t *item = create_panel(g_notif_list, UI_PANEL_W, 48);
            lv_obj_t *icon_box = create_panel(item, 24, 24);
            lv_obj_t *icon_label = create_label(icon_box, "N", C_WHITE, FONT_CAPTION);

            lv_obj_set_style_bg_color(icon_box, lv_color_hex(i == 0 ? C_BLUE : (i == 1 ? C_GREEN : (i == 2 ? C_RED : C_PURPLE))), 0);
            lv_obj_set_style_border_width(icon_box, 0, 0);
            lv_obj_align(icon_box, LV_ALIGN_LEFT_MID, 10, 0);
            lv_obj_center(icon_label);

            g_notif_text[i] = create_label(item, "", C_TEXT, FONT_BODY);
            lv_obj_set_width(g_notif_text[i], 144);
            lv_label_set_long_mode(g_notif_text[i], LV_LABEL_LONG_WRAP);
            lv_obj_align(g_notif_text[i], LV_ALIGN_LEFT_MID, 42, 0);

            g_notif_time[i] = create_label(item, "", C_DIM2, FONT_CAPTION);
            lv_obj_align(g_notif_time[i], LV_ALIGN_RIGHT_MID, -10, 0);
        }
    }

    g_notif_hint = create_label(g_notif_overlay, "", C_DIM2, FONT_HINT);
    if (g_notif_hint != NULL) {
        lv_obj_add_flag(g_notif_hint, LV_OBJ_FLAG_HIDDEN);
    }
}

static void create_scene_page(void)
{
    lv_obj_t *content;
    lv_obj_t *back_btn;
    uint32_t i;
    const uint32_t colors[UI_SCENE_COUNT] = { C_ORANGE, C_CYAN, C_PURPLE, C_BLUE };

    g_page_scene = create_page_root(GATEWAY_PAGE_SCENE);
    if (g_page_scene == NULL) {
        return;
    }
    back_btn = create_back_button(g_page_scene);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);
    g_scene_title = create_subpage_title(g_page_scene);
    content = create_subpage_scroll(g_page_scene);

    g_scene_status = create_label(content, "", C_DIM, FONT_BODY);

    for (i = 0; i < UI_SCENE_COUNT; i++) {
        lv_obj_t *card = create_panel(content, UI_PANEL_W, 58);
        lv_obj_t *tag = create_panel(card, 32, 32);
        lv_obj_t *tag_text = create_label(tag, "S", C_WHITE, FONT_BODY);
        lv_obj_t *arrow = create_label(card, ">", C_DIM2, FONT_BODY);

        g_scene_card[i] = card;
        lv_obj_set_style_bg_color(tag, lv_color_hex(colors[i]), 0);
        lv_obj_set_style_border_width(tag, 0, 0);
        lv_obj_align(tag, LV_ALIGN_LEFT_MID, 10, 0);
        lv_obj_center(tag_text);

        g_scene_name[i] = create_label(card, "", C_TEXT, FONT_BODY);
        lv_obj_align(g_scene_name[i], LV_ALIGN_TOP_LEFT, 52, 10);
        g_scene_desc[i] = create_label(card, "", C_DIM, FONT_CAPTION);
        lv_obj_align(g_scene_desc[i], LV_ALIGN_TOP_LEFT, 52, 32);
        lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, -10, 0);

        make_clickable(card);
        lv_obj_add_event_cb(card, scene_card_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
}

static void create_lighting_page(void)
{
    lv_obj_t *content;
    lv_obj_t *back_btn;
    uint32_t i;
    const uint32_t light_colors[UI_LIGHT_CARD_COUNT] = { C_ORANGE, C_YELLOW };

    g_page_lighting = create_page_root(GATEWAY_PAGE_LIGHTING);
    if (g_page_lighting == NULL) {
        return;
    }
    back_btn = create_back_button(g_page_lighting);
    if (back_btn != NULL) {
        lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);
    }
    g_light_title = create_subpage_title(g_page_lighting);
    content = create_subpage_scroll(g_page_lighting);
    if (content == NULL) {
        goto fail;
    }

    g_light_status = create_label(content, "", C_DIM, FONT_BODY);
    if (g_light_status == NULL) {
        goto fail;
    }

    {
        lv_obj_t *grid = create_base_obj(content);
        if (grid == NULL) {
            goto fail;
        }
        lv_obj_set_size(grid, UI_PANEL_W, 84);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(grid, UI_CARD_GAP, 0);

        for (i = 0; i < UI_LIGHT_CARD_COUNT; i++) {
            lv_obj_t *card = create_panel(grid, UI_HALF_W, 84);
            lv_obj_t *icon_box;
            lv_obj_t *icon;

            if (card == NULL) {
                goto fail;
            }
            icon_box = create_panel(card, 34, 34);
            if (icon_box == NULL) {
                goto fail;
            }
            icon = create_label(icon_box, "L", C_WHITE, FONT_BODY);
            if (icon == NULL) {
                goto fail;
            }

            g_light_cards[i] = card;
            lv_obj_add_event_cb(card, light_card_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
            make_clickable(card);

            lv_obj_set_style_bg_color(icon_box, lv_color_hex(light_colors[i]), 0);
            lv_obj_set_style_border_width(icon_box, 0, 0);
            lv_obj_align(icon_box, LV_ALIGN_TOP_LEFT, 10, 10);
            lv_obj_center(icon);

            g_light_card_name[i] = create_label(card, "", C_TEXT, FONT_BODY);
            if (g_light_card_name[i] == NULL) {
                goto fail;
            }
            lv_obj_align(g_light_card_name[i], LV_ALIGN_TOP_LEFT, 10, 50);

            g_light_card_state[i] = create_label(card, "", C_DIM, FONT_CAPTION);
            if (g_light_card_state[i] == NULL) {
                goto fail;
            }
            lv_obj_align(g_light_card_state[i], LV_ALIGN_TOP_LEFT, 10, 66);
        }
    }

    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 64);
        if (panel == NULL) {
            goto fail;
        }
        g_light_brightness_label = create_label(panel, "", C_DIM, FONT_CAPTION);
        if (g_light_brightness_label == NULL) {
            goto fail;
        }
        lv_obj_align(g_light_brightness_label, LV_ALIGN_TOP_LEFT, 10, 8);

        g_light_slider_brightness = lv_slider_create(panel);
        if (g_light_slider_brightness == NULL) {
            goto fail;
        }
        lv_obj_set_size(g_light_slider_brightness, 150, 12);
        lv_obj_align(g_light_slider_brightness, LV_ALIGN_LEFT_MID, 10, 10);
        lv_slider_set_range(g_light_slider_brightness, 0, 100);
        lv_obj_add_event_cb(g_light_slider_brightness, slider_event_cb, LV_EVENT_ALL,
            (void *)(uintptr_t)SLIDER_LIGHT_BRIGHTNESS);
        style_slider(g_light_slider_brightness);
        make_clickable(g_light_slider_brightness);

        g_light_brightness_value = create_label(panel, "80%", C_TEXT, FONT_BODY);
        if (g_light_brightness_value == NULL) {
            goto fail;
        }
        lv_obj_align(g_light_brightness_value, LV_ALIGN_RIGHT_MID, -10, 10);
    }

    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 64);
        if (panel == NULL) {
            goto fail;
        }
        g_light_cct_label = create_label(panel, "", C_DIM, FONT_CAPTION);
        if (g_light_cct_label == NULL) {
            goto fail;
        }
        lv_obj_align(g_light_cct_label, LV_ALIGN_TOP_LEFT, 10, 8);

        g_light_slider_cct = lv_slider_create(panel);
        if (g_light_slider_cct == NULL) {
            goto fail;
        }
        lv_obj_set_size(g_light_slider_cct, 150, 12);
        lv_obj_align(g_light_slider_cct, LV_ALIGN_LEFT_MID, 10, 10);
        lv_slider_set_range(g_light_slider_cct, 0, 100);
        lv_obj_add_event_cb(g_light_slider_cct, slider_event_cb, LV_EVENT_ALL,
            (void *)(uintptr_t)SLIDER_LIGHT_CCT);
        style_slider(g_light_slider_cct);
        make_clickable(g_light_slider_cct);

        g_light_cct_value = create_label(panel, "50%", C_TEXT, FONT_BODY);
        if (g_light_cct_value == NULL) {
            goto fail;
        }
        lv_obj_align(g_light_cct_value, LV_ALIGN_RIGHT_MID, -10, 10);
    }

    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 292);
        if (panel == NULL) {
            goto fail;
        }

        g_light_rgb_title = create_label(panel, "", C_TEXT, FONT_BODY);
        if (g_light_rgb_title == NULL) {
            goto fail;
        }
        lv_obj_align(g_light_rgb_title, LV_ALIGN_TOP_LEFT, 10, 10);
        g_light_rgb_status = create_label(panel, "", C_DIM, FONT_CAPTION);
        if (g_light_rgb_status == NULL) {
            goto fail;
        }
        lv_obj_align(g_light_rgb_status, LV_ALIGN_TOP_LEFT, 10, 30);

        g_light_rgb_power_btn = create_base_obj(panel);
        if (g_light_rgb_power_btn == NULL) {
            goto fail;
        }
        lv_obj_set_size(g_light_rgb_power_btn, 58, 28);
        lv_obj_align(g_light_rgb_power_btn, LV_ALIGN_TOP_RIGHT, -10, 10);
        g_light_rgb_power_text = create_label(g_light_rgb_power_btn, "", C_WHITE, FONT_CAPTION);
        if (g_light_rgb_power_text == NULL) {
            goto fail;
        }
        lv_obj_center(g_light_rgb_power_text);
        make_clickable(g_light_rgb_power_btn);
        lv_obj_add_event_cb(g_light_rgb_power_btn, light_rgb_power_event_cb, LV_EVENT_CLICKED, NULL);

        g_light_rgb_color_title = create_label(panel, "", C_DIM, FONT_HINT);
        if (g_light_rgb_color_title == NULL) {
            goto fail;
        }
        lv_obj_align(g_light_rgb_color_title, LV_ALIGN_TOP_LEFT, 10, 58);

        g_light_rgb_color_wheel = lv_canvas_create(panel);
        if (g_light_rgb_color_wheel == NULL) {
            goto fail;
        }
        lv_canvas_set_buffer(g_light_rgb_color_wheel, g_light_rgb_wheel_buf,
            UI_RGB_WHEEL_SIZE, UI_RGB_WHEEL_SIZE, LV_COLOR_FORMAT_RGB565);
        lv_obj_align(g_light_rgb_color_wheel, LV_ALIGN_TOP_MID, 0, 72);
        lv_obj_set_style_radius(g_light_rgb_color_wheel, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(g_light_rgb_color_wheel, 0, 0);
        make_clickable(g_light_rgb_color_wheel);
        lv_obj_add_event_cb(g_light_rgb_color_wheel, light_rgb_wheel_event_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(g_light_rgb_color_wheel, light_rgb_wheel_event_cb, LV_EVENT_PRESSING, NULL);
        ui_rgb_wheel_draw();

        g_light_rgb_color_preview = create_base_obj(panel);
        if (g_light_rgb_color_preview == NULL) {
            goto fail;
        }
        lv_obj_set_size(g_light_rgb_color_preview, 52, 52);
        lv_obj_align_to(g_light_rgb_color_preview, g_light_rgb_color_wheel, LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_style_radius(g_light_rgb_color_preview, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(g_light_rgb_color_preview, 2, 0);
        lv_obj_set_style_border_color(g_light_rgb_color_preview, lv_color_hex(C_WHITE), 0);
        lv_obj_set_style_bg_opa(g_light_rgb_color_preview, LV_OPA_COVER, 0);
        lv_obj_clear_flag(g_light_rgb_color_preview, LV_OBJ_FLAG_CLICKABLE);

        g_light_rgb_effect_title = create_label(panel, "", C_DIM, FONT_HINT);
        if (g_light_rgb_effect_title == NULL) {
            goto fail;
        }
        lv_obj_align(g_light_rgb_effect_title, LV_ALIGN_TOP_LEFT, 10, 214);

        for (i = 0; i < UI_RGB_EFFECT_COUNT; i++) {
            g_light_rgb_effect_btn[i] = create_base_obj(panel);
            if (g_light_rgb_effect_btn[i] == NULL) {
                goto fail;
            }
            lv_obj_set_size(g_light_rgb_effect_btn[i], 58, 24);
            lv_obj_align(g_light_rgb_effect_btn[i], LV_ALIGN_TOP_LEFT,
                10 + (int32_t)(i % 3U) * 68, 232 + (int32_t)(i / 3U) * 28);
            lv_obj_set_style_radius(g_light_rgb_effect_btn[i], 6, 0);
            lv_obj_set_style_border_width(g_light_rgb_effect_btn[i], 1, 0);
            g_light_rgb_effect_text[i] = create_label(g_light_rgb_effect_btn[i],
                g_lang_cn ? g_ui_rgb_effects[i].name_cn : g_ui_rgb_effects[i].name_en, C_WHITE, FONT_HINT);
            if (g_light_rgb_effect_text[i] == NULL) {
                goto fail;
            }
            lv_obj_center(g_light_rgb_effect_text[i]);
            make_clickable(g_light_rgb_effect_btn[i]);
            lv_obj_add_event_cb(g_light_rgb_effect_btn[i], light_rgb_effect_event_cb, LV_EVENT_CLICKED,
                (void *)(uintptr_t)i);
        }
    }
    return;

fail:
    destroy_dynamic_page(GATEWAY_PAGE_LIGHTING);
}

static void create_environment_page(void)
{
    lv_obj_t *content;
    lv_obj_t *back_btn;
    uint32_t i;
    const uint32_t colors[UI_ENV_CARD_COUNT] = {
        C_ORANGE, C_BLUE, C_YELLOW, C_PURPLE, C_RED, C_WHITE, C_GRAY, C_GRAY, C_GRAY
    };

    g_page_environment = create_page_root(GATEWAY_PAGE_ENVIRONMENT);
    if (g_page_environment == NULL) {
        return;
    }
    back_btn = create_back_button(g_page_environment);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);
    g_env_title = create_subpage_title(g_page_environment);
    content = create_subpage_scroll(g_page_environment);

    {
        lv_obj_t *grid = create_base_obj(content);
        lv_obj_set_size(grid, UI_PANEL_W, 298);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_column(grid, UI_CARD_GAP, 0);
        lv_obj_set_style_pad_row(grid, UI_CARD_GAP, 0);

        for (i = 0; i < UI_ENV_CARD_COUNT; i++) {
            lv_obj_t *card = create_panel(grid, UI_HALF_W, 84);

            g_env_cards[i] = card;
            lv_obj_set_style_bg_color(card, lv_color_hex(C_PANEL_SOFT), 0);
            g_env_value[i] = create_label(card, "--", colors[i], FONT_NUMERIC);
            lv_obj_align(g_env_value[i], LV_ALIGN_TOP_MID, 0, 10);
            g_env_unit[i] = create_label(card, "", C_DIM, FONT_CAPTION);
            lv_obj_align(g_env_unit[i], LV_ALIGN_TOP_MID, 0, 38);
            g_env_label[i] = create_label(card, "", C_TEXT, FONT_CAPTION);
            lv_obj_align(g_env_label[i], LV_ALIGN_BOTTOM_MID, 0, -18);
            g_env_status[i] = create_label(card, "", C_DIM2, FONT_HINT);
            lv_obj_align(g_env_status[i], LV_ALIGN_BOTTOM_MID, 0, -6);
            if (i >= 6U) {
                lv_obj_add_flag(card, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void create_appliance_page(void)
{
    lv_obj_t *content;
    lv_obj_t *back_btn;
    uint32_t i;

    g_page_appliance = create_page_root(GATEWAY_PAGE_APPLIANCE);
    if (g_page_appliance == NULL) {
        return;
    }
    back_btn = create_back_button(g_page_appliance);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);
    g_app_title = create_subpage_title(g_page_appliance);
    content = create_subpage_scroll(g_page_appliance);

    {
        lv_obj_t *grid = create_base_obj(content);
        lv_obj_set_size(grid, UI_PANEL_W, 150);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_column(grid, UI_CARD_GAP, 0);
        lv_obj_set_style_pad_row(grid, UI_CARD_GAP, 0);

        for (i = 0; i < UI_RELAY_COUNT; i++) {
            lv_obj_t *card = create_panel(grid, UI_HALF_W, 70);

            g_app_cards[i] = card;
            lv_obj_add_event_cb(card, relay_card_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
            make_clickable(card);

            g_app_card_name[i] = create_label(card, "", C_TEXT, FONT_BODY);
            lv_obj_align(g_app_card_name[i], LV_ALIGN_TOP_LEFT, 10, 12);
            g_app_card_state[i] = create_label(card, "", C_DIM, FONT_CAPTION);
            lv_obj_align(g_app_card_state[i], LV_ALIGN_TOP_LEFT, 10, 38);
        }
    }

    {
        lv_obj_t *ir_panel = create_panel(content, UI_PANEL_W, 72);
        lv_obj_t *tag = create_panel(ir_panel, 32, 24);
        lv_obj_t *tag_label = create_label(tag, "IR", C_WHITE, FONT_CAPTION);

        lv_obj_set_style_bg_color(tag, lv_color_hex(C_RED), 0);
        lv_obj_set_style_border_width(tag, 0, 0);
        lv_obj_align(tag, LV_ALIGN_TOP_LEFT, 10, 10);
        lv_obj_center(tag_label);

        g_app_ir_title = create_label(ir_panel, "", C_TEXT, FONT_BODY);
        lv_obj_align(g_app_ir_title, LV_ALIGN_TOP_LEFT, 52, 12);
        g_app_ir_desc = create_label(ir_panel, "", C_DIM, FONT_CAPTION);
        lv_obj_set_width(g_app_ir_desc, 150);
        lv_label_set_long_mode(g_app_ir_desc, LV_LABEL_LONG_WRAP);
        lv_obj_align(g_app_ir_desc, LV_ALIGN_TOP_LEFT, 52, 32);
        g_app_ir_status = create_label(ir_panel, "", C_BLUE, FONT_CAPTION);
        lv_obj_align(g_app_ir_status, LV_ALIGN_BOTTOM_RIGHT, -10, -10);
    }

    {
        lv_obj_t *rs485_panel = create_panel(content, UI_PANEL_W, 58);
        lv_obj_t *title = create_label(rs485_panel, "RS485", C_TEXT, FONT_BODY);
        lv_obj_t *desc = create_label(rs485_panel, "Manual UART test frame", C_DIM, FONT_CAPTION);
        lv_obj_t *btn = create_base_obj(rs485_panel);

        lv_obj_align(title, LV_ALIGN_TOP_LEFT, 10, 8);
        lv_obj_align(desc, LV_ALIGN_TOP_LEFT, 10, 30);
        g_app_rs485_status = desc;

        lv_obj_set_size(btn, 86, 28);
        lv_obj_align(btn, LV_ALIGN_RIGHT_MID, -10, 0);
        g_app_rs485_btn_text = create_label(btn, "RS485 Test", C_WHITE, FONT_HINT);
        lv_obj_center(g_app_rs485_btn_text);
        make_clickable(btn);
        style_action_button(btn, true, true);
        lv_obj_add_event_cb(btn, rs485_test_event_cb, LV_EVENT_CLICKED, NULL);
    }

    {
        lv_obj_t *grid = create_base_obj(content);

        lv_obj_set_size(grid, UI_PANEL_W, 180);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_column(grid, UI_CARD_GAP, 0);
        lv_obj_set_style_pad_row(grid, UI_CARD_GAP, 0);

        for (i = 0; i < UI_IR_SLOT_COUNT; i++) {
            lv_obj_t *card = create_panel(grid, UI_HALF_W, 86);

            g_app_ir_slot_card[i] = card;
            lv_obj_set_style_bg_color(card, lv_color_hex(C_PANEL_SOFT), 0);
            g_app_ir_slot_name[i] = create_label(card, "", C_TEXT, FONT_CAPTION);
            lv_obj_align(g_app_ir_slot_name[i], LV_ALIGN_TOP_LEFT, 8, 8);
            g_app_ir_slot_state[i] = create_label(card, "", C_DIM, FONT_HINT);
            lv_obj_align(g_app_ir_slot_state[i], LV_ALIGN_TOP_LEFT, 8, 27);

            g_app_ir_learn_btn[i] = create_base_obj(card);
            lv_obj_set_size(g_app_ir_learn_btn[i], 42, 22);
            lv_obj_align(g_app_ir_learn_btn[i], LV_ALIGN_BOTTOM_LEFT, 8, -8);
            g_app_ir_learn_text[i] = create_label(g_app_ir_learn_btn[i], "", C_WHITE, FONT_HINT);
            lv_obj_center(g_app_ir_learn_text[i]);
            make_clickable(g_app_ir_learn_btn[i]);
            lv_obj_add_event_cb(g_app_ir_learn_btn[i], ir_learn_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

            g_app_ir_send_btn[i] = create_base_obj(card);
            lv_obj_set_size(g_app_ir_send_btn[i], 42, 22);
            lv_obj_align(g_app_ir_send_btn[i], LV_ALIGN_BOTTOM_RIGHT, -8, -8);
            g_app_ir_send_text[i] = create_label(g_app_ir_send_btn[i], "", C_WHITE, FONT_HINT);
            lv_obj_center(g_app_ir_send_text[i]);
            make_clickable(g_app_ir_send_btn[i]);
            lv_obj_add_event_cb(g_app_ir_send_btn[i], ir_send_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        }
    }
}

static void create_security_page(void)
{
    lv_obj_t *content;
    lv_obj_t *back_btn;
    const char *names[6] = { "Door", "Smoke", "Water", "Button", "Armed", "Alarm" };

    g_page_security = create_page_root(GATEWAY_PAGE_SECURITY);
    if (g_page_security == NULL) {
        return;
    }
    back_btn = create_back_button(g_page_security);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);
    g_security_title = create_subpage_title(g_page_security);
    content = create_subpage_scroll(g_page_security);

    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 62);
        lv_obj_t *tag = create_panel(panel, 34, 34);
        lv_obj_t *tag_label = create_label(tag, "S", C_WHITE, FONT_BODY);

        lv_obj_set_style_bg_color(tag, lv_color_hex(C_RED), 0);
        lv_obj_set_style_border_width(tag, 0, 0);
        lv_obj_align(tag, LV_ALIGN_LEFT_MID, 10, 0);
        lv_obj_center(tag_label);
        g_security_summary = create_label(panel, "", C_TEXT, FONT_BODY);
        lv_obj_set_width(g_security_summary, 150);
        lv_label_set_long_mode(g_security_summary, LV_LABEL_LONG_WRAP);
        lv_obj_align(g_security_summary, LV_ALIGN_LEFT_MID, 54, 0);
    }

    {
        lv_obj_t *grid = create_base_obj(content);
        lv_obj_set_size(grid, UI_PANEL_W, 246);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_column(grid, UI_CARD_GAP, 0);
        lv_obj_set_style_pad_row(grid, UI_CARD_GAP, 0);

        for (uint32_t i = 0; i < 6U; i++) {
            lv_obj_t *card = create_panel(grid, UI_HALF_W, 74);

            g_security_status[i] = create_label(card, names[i], C_DIM, FONT_CAPTION);
            lv_obj_align(g_security_status[i], LV_ALIGN_TOP_LEFT, 10, 10);
            g_security_status_value[i] = create_label(card, "--", C_TEXT, FONT_BODY);
            lv_obj_align(g_security_status_value[i], LV_ALIGN_TOP_LEFT, 10, 34);
        }
    }
}

static void create_heart_page(void)
{
    lv_obj_t *content;
    lv_obj_t *back_btn;
    uint32_t i;

    g_page_heart = create_page_root(GATEWAY_PAGE_HEART_RATE);
    if (g_page_heart == NULL) {
        return;
    }
    back_btn = create_back_button(g_page_heart);
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);
    g_heart_title = create_subpage_title(g_page_heart);
    content = create_subpage_scroll(g_page_heart);

    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 146);

        lv_obj_set_style_bg_color(panel, lv_color_hex(C_PANEL_SOFT), 0);
        g_heart_value = create_label(panel, "--", C_RED, FONT_NUMERIC);
        lv_obj_align(g_heart_value, LV_ALIGN_TOP_MID, 0, 14);
        lv_obj_set_style_text_font(g_heart_value, &lv_font_montserrat_24, 0);
        g_heart_unit = create_label(panel, "BPM", C_DIM, FONT_BODY);
        lv_obj_align(g_heart_unit, LV_ALIGN_TOP_MID, 0, 44);
        g_heart_status = create_label(panel, "", C_GREEN, FONT_BODY);
        lv_obj_align(g_heart_status, LV_ALIGN_TOP_MID, 0, 68);
        g_heart_device = create_label(panel, "", C_DIM, FONT_CAPTION);
        lv_obj_align(g_heart_device, LV_ALIGN_TOP_MID, 0, 90);

        {
            lv_obj_t *bars = create_base_obj(panel);
            lv_obj_set_size(bars, 170, 22);
            lv_obj_align(bars, LV_ALIGN_BOTTOM_MID, 0, -10);
            lv_obj_set_flex_flow(bars, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(bars, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
            lv_obj_set_style_pad_column(bars, 3, 0);

            for (i = 0; i < UI_HEART_BAR_COUNT; i++) {
                g_heart_bar[i] = create_base_obj(bars);
                lv_obj_set_size(g_heart_bar[i], 4, 8);
                lv_obj_set_style_radius(g_heart_bar[i], 2, 0);
                lv_obj_set_style_bg_color(g_heart_bar[i], lv_color_hex(0x5F2A32), 0);
                lv_obj_set_style_bg_opa(g_heart_bar[i], LV_OPA_COVER, 0);
            }
        }
    }

    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 86);
        lv_obj_t *row1 = create_label(panel, "Range", C_DIM, FONT_CAPTION);
        lv_obj_t *row2 = create_label(panel, "Average", C_DIM, FONT_CAPTION);
        lv_obj_t *row3 = create_label(panel, "RSSI", C_DIM, FONT_CAPTION);

        lv_obj_align(row1, LV_ALIGN_TOP_LEFT, 10, 12);
        lv_obj_align(row2, LV_ALIGN_TOP_LEFT, 10, 34);
        lv_obj_align(row3, LV_ALIGN_TOP_LEFT, 10, 56);

        g_heart_range_value = create_label(panel, "60-100 bpm", C_TEXT, FONT_CAPTION);
        lv_obj_align(g_heart_range_value, LV_ALIGN_TOP_RIGHT, -10, 12);
        g_heart_avg_value = create_label(panel, "74 bpm", C_TEXT, FONT_CAPTION);
        lv_obj_align(g_heart_avg_value, LV_ALIGN_TOP_RIGHT, -10, 34);
        g_heart_rssi_value = create_label(panel, "-54 dBm", C_TEXT, FONT_CAPTION);
        lv_obj_align(g_heart_rssi_value, LV_ALIGN_TOP_RIGHT, -10, 56);
    }
}

static void create_settings_page(void)
{
    lv_obj_t *content;
    lv_obj_t *back_btn;
    uint32_t i;

    g_page_settings = create_page_root(GATEWAY_PAGE_PERIPHERALS);
    if (g_page_settings == NULL) {
        return;
    }
    back_btn = create_back_button(g_page_settings);
    if (back_btn != NULL) {
        lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, NULL);
    }
    g_settings_title = create_subpage_title(g_page_settings);
    content = create_subpage_scroll(g_page_settings);
    if (content == NULL) {
        return;
    }

    g_settings_sec_theme = create_label(content, "", C_DIM2, FONT_HINT);
    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 54);
        lv_obj_t *row = create_base_obj(panel);
        lv_obj_set_size(row, 112, 24);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(row, 8, 0);

        g_settings_theme_label = create_label(panel, "", C_TEXT, FONT_BODY);
        lv_obj_align(g_settings_theme_label, LV_ALIGN_LEFT_MID, 10, 0);

        for (i = 0; i < UI_THEME_COUNT; i++) {
            g_theme_dot[i] = create_base_obj(row);
            lv_obj_set_size(g_theme_dot[i], 22, 22);
            lv_obj_set_style_radius(g_theme_dot[i], 6, 0);
            lv_obj_set_style_bg_opa(g_theme_dot[i], LV_OPA_COVER, 0);
            lv_obj_add_event_cb(g_theme_dot[i], theme_dot_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
            make_clickable(g_theme_dot[i]);
        }
        lv_obj_align(row, LV_ALIGN_RIGHT_MID, -10, 0);
    }

    g_settings_sec_lang = create_label(content, "", C_DIM2, FONT_HINT);
    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 54);

        g_settings_lang_label = create_label(panel, "", C_TEXT, FONT_BODY);
        lv_obj_align(g_settings_lang_label, LV_ALIGN_LEFT_MID, 10, 0);

        g_lang_btn_en = create_panel(panel, 40, 26);
        g_lang_btn_cn = create_panel(panel, 40, 26);
        g_lang_btn_en_text = create_label(g_lang_btn_en, "EN", C_WHITE, FONT_CAPTION);
        g_lang_btn_cn_text = create_label(g_lang_btn_cn, "中", C_WHITE, FONT_CAPTION);
        lv_obj_add_event_cb(g_lang_btn_en, language_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)0);
        lv_obj_add_event_cb(g_lang_btn_cn, language_event_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)1);
        make_clickable(g_lang_btn_en);
        make_clickable(g_lang_btn_cn);
        lv_obj_align(g_lang_btn_cn, LV_ALIGN_RIGHT_MID, -10, 0);
        lv_obj_align_to(g_lang_btn_en, g_lang_btn_cn, LV_ALIGN_OUT_LEFT_MID, -8, 0);
        lv_obj_center(g_lang_btn_en_text);
        lv_obj_center(g_lang_btn_cn_text);
    }

    g_settings_sec_conn = create_label(content, "", C_DIM2, FONT_HINT);
    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 160);

        for (i = 0; i < UI_CONN_COUNT; i++) {
            lv_obj_t *row = create_base_obj(panel);
            lv_obj_set_size(row, UI_PANEL_W - 20, 22);
            lv_obj_align(row, LV_ALIGN_TOP_LEFT, 10, 10 + (int32_t)i * 24);
            g_conn_name[i] = create_label(row, "", C_TEXT, FONT_BODY);
            lv_obj_align(g_conn_name[i], LV_ALIGN_LEFT_MID, 0, 0);
            g_conn_value[i] = create_label(row, "", C_DIM, FONT_CAPTION);
            lv_obj_set_width(g_conn_value[i], 118);
            lv_label_set_long_mode(g_conn_value[i], LV_LABEL_LONG_DOT);
            lv_obj_align(g_conn_value[i], LV_ALIGN_RIGHT_MID, 0, 0);
        }
    }

    g_settings_sec_display = create_label(content, "", C_DIM2, FONT_HINT);
    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 62);

        g_display_brightness_name = create_label(panel, "", C_TEXT, FONT_BODY);
        lv_obj_align(g_display_brightness_name, LV_ALIGN_TOP_LEFT, 10, 12);
        g_display_brightness_slider = lv_slider_create(panel);
        lv_obj_set_size(g_display_brightness_slider, 136, 12);
        lv_obj_align(g_display_brightness_slider, LV_ALIGN_LEFT_MID, 10, 10);
        lv_slider_set_range(g_display_brightness_slider, 10, 100);
        lv_obj_add_event_cb(g_display_brightness_slider, slider_event_cb, LV_EVENT_ALL,
            (void *)(uintptr_t)SLIDER_DISPLAY_BRIGHTNESS);
        style_slider(g_display_brightness_slider);
        make_clickable(g_display_brightness_slider);

        g_display_brightness_value = create_label(panel, "80%", C_TEXT, FONT_BODY);
        lv_obj_align(g_display_brightness_value, LV_ALIGN_RIGHT_MID, -10, 10);
    }

    for (i = 0; i < 3; i++) {
        g_about_name[i] = NULL;
        g_about_value[i] = NULL;
    }
    g_settings_sec_about = NULL;

    g_settings_sec_actions = create_label(content, "", C_DIM2, FONT_HINT);
    for (i = 0; i < UI_ACTION_COUNT; i++) {
        g_action_btn[i] = NULL;
        g_action_btn_text[i] = NULL;
    }
    {
        lv_obj_t *panel = create_panel(content, UI_PANEL_W, 96);

        for (i = 0; i < (sizeof(g_settings_action_visible) / sizeof(g_settings_action_visible[0])); i++) {
            uint8_t action_index = g_settings_action_visible[i];
            uint32_t row = i / 2U;
            uint32_t col = i % 2U;
            g_action_btn[action_index] = create_base_obj(panel);
            lv_obj_set_size(g_action_btn[action_index], UI_HALF_W, 32);
            lv_obj_align(g_action_btn[action_index], LV_ALIGN_TOP_LEFT,
                10 + (int32_t)col * (UI_HALF_W + UI_CARD_GAP), 10 + (int32_t)row * 42);
            g_action_btn_text[action_index] = create_label(g_action_btn[action_index], "", C_WHITE, FONT_CAPTION);
            lv_obj_center(g_action_btn_text[action_index]);
            style_action_button(g_action_btn[action_index], true, true);
            make_clickable(g_action_btn[action_index]);
            lv_obj_add_event_cb(g_action_btn[action_index], settings_action_event_cb,
                LV_EVENT_CLICKED, (void *)(uintptr_t)action_index);
        }
    }
}

static void refresh_home(void)
{
    char buf[128];
    uint8_t hour = current_hour();
    ui_theme_t theme = current_theme();
    uint32_t dot_on = theme.accent;
    int16_t temp = (int16_t)g_state.env_temperature_tenths;
    uint8_t light_on_count = (uint8_t)((g_state.light_on ? 1U : 0U) + (g_light_aux_on ? 1U : 0U));
    uint8_t relay_on_count = 0;
    bool ble_online = g_state.ble_ready || g_state.ble_connected || g_state.heart_rate_online;

    if (g_page_home == NULL) {
        return;
    }

    for (uint32_t i = 0; i < UI_RELAY_COUNT; i++) {
        if ((g_state.appliance_relay_mask & (1U << i)) != 0U) {
            relay_on_count++;
        }
    }

    lv_label_set_text(g_home_greeting,
        hour < 12 ? lang_text("Good Morning", "早上好") :
        hour < 18 ? lang_text("Good Afternoon", "下午好") :
                    lang_text("Good Evening", "晚上好"));
    set_label_font(g_home_greeting, FONT_TITLE);

    snprintf(buf, sizeof(buf), g_lang_cn ? "%u 设备在线" : "%u devices online", g_state.online_devices);
    lv_label_set_text(g_home_subtitle, buf);
    set_label_font(g_home_subtitle, FONT_BODY);

    lv_obj_set_style_bg_color(g_home_dots[0], lv_color_hex(g_state.sle_online ? dot_on : C_DIM2), 0);
    lv_obj_set_style_bg_color(g_home_dots[1], lv_color_hex(ble_online ? dot_on : C_DIM2), 0);
    lv_obj_set_style_bg_color(g_home_dots[2], lv_color_hex(g_state.wifi_online ? dot_on : C_DIM2), 0);
    lv_obj_set_style_bg_color(g_home_dots[3], lv_color_hex(g_state.online_devices > 0 ? dot_on : C_DIM2), 0);
    lv_label_set_text(g_home_dot_text[0], "SLE");
    lv_label_set_text(g_home_dot_text[1], "BLE");
    lv_label_set_text(g_home_dot_text[2], "WiFi");
    snprintf(buf, sizeof(buf), g_lang_cn ? "%u 设备" : "%u dev", g_state.online_devices);
    lv_label_set_text(g_home_dot_text[3], buf);

    for (uint32_t i = 0; i < 4; i++) {
        set_label_font(g_home_dot_text[i], FONT_CAPTION);
    }

    for (uint32_t i = 0; i < UI_MENU_COUNT; i++) {
        bool node_card = false;
        bool online = false;

        switch (g_menu_items[i].page_id) {
            case GATEWAY_PAGE_LIGHTING:
                node_card = true;
                online = g_state.light_online;
                break;
            case GATEWAY_PAGE_ENVIRONMENT:
                node_card = true;
                online = g_state.env_online;
                break;
            case GATEWAY_PAGE_APPLIANCE:
                node_card = true;
                online = g_state.appliance_online;
                break;
            case GATEWAY_PAGE_SECURITY:
                node_card = true;
                online = g_state.security_online;
                break;
            case GATEWAY_PAGE_HEART_RATE:
                node_card = true;
                online = g_state.heart_rate_online;
                break;
            default:
                break;
        }

        lv_label_set_text(g_home_menu_name[i], lang_text(g_menu_items[i].name_en, g_menu_items[i].name_cn));
        set_label_font(g_home_menu_name[i], FONT_BODY);
        lv_obj_set_style_border_color(g_home_menu_card[i],
            lv_color_hex(node_card ? (online ? theme.accent : C_LINE) : C_LINE), 0);
        lv_obj_set_style_border_width(g_home_menu_card[i],
            node_card ? (online ? 2 : 1) : 1, 0);
        lv_obj_set_style_bg_color(g_home_menu_card[i],
            lv_color_hex(node_card ? (online ? C_PANEL_ALT : C_PANEL_SOFT) : C_PANEL), 0);
        lv_obj_set_style_text_color(g_home_menu_name[i],
            lv_color_hex(C_TEXT), 0);
    }

    lv_label_set_text(g_home_menu_desc[0],
        lang_text("One tap for Home / Away / Sleep / Movie", "一键执行回家/离家/睡眠/观影"));

    snprintf(buf, sizeof(buf), g_lang_cn ? "2 路灯光，%u 路开启" : "2 lights, %u on", light_on_count);
    lv_label_set_text(g_home_menu_desc[1], buf);
    if (!g_state.light_online) {
        lv_label_set_text(g_home_menu_desc[1], lang_text("Lighting node offline", "照明节点离线"));
    }

    snprintf(buf, sizeof(buf), "%d.%dC  %u%%  %ulx", temp / 10,
        temp >= 0 ? (temp % 10) : -(temp % 10),
        g_state.env_humidity_tenths / 10, g_state.env_light_lux);
    lv_label_set_text(g_home_menu_desc[2], buf);
    if (!g_state.env_online) {
        lv_label_set_text(g_home_menu_desc[2], lang_text("Environment node offline", "环境节点离线"));
    }

    snprintf(buf, sizeof(buf), g_lang_cn ? "4 路继电器，%u 路开启" : "4 relays, %u on", relay_on_count);
    lv_label_set_text(g_home_menu_desc[3], buf);
    if (!g_state.appliance_online) {
        lv_label_set_text(g_home_menu_desc[3], lang_text("Appliance node offline", "家电节点离线"));
    }

    if (g_state.security_online) {
        snprintf(buf, sizeof(buf), g_lang_cn ? "门%s 烟%s 水%s" : "Door %s Smoke %s Water %s",
            g_state.security_door_open ? "开" : "关",
            g_state.security_smoke_alarm ? "警" : "常",
            g_state.security_water_alarm ? "警" : "常");
    } else {
        snprintf(buf, sizeof(buf), "%s", lang_text("Security node offline", "安防节点离线"));
    }
    lv_label_set_text(g_home_menu_desc[4], buf);

    if (g_state.heart_rate_online) {
        snprintf(buf, sizeof(buf), "%u bpm, BLE Watch", g_state.heart_rate_bpm);
    } else {
        snprintf(buf, sizeof(buf), "%s", lang_text("Searching watch", "搜索手表中"));
    }
    lv_label_set_text(g_home_menu_desc[5], buf);

    lv_label_set_text(g_home_menu_desc[6], lang_text("Theme, Language, BLE", "主题、语言、BLE"));

    for (uint32_t i = 0; i < UI_MENU_COUNT; i++) {
        set_label_font(g_home_menu_desc[i], FONT_CAPTION);
    }

    lv_label_set_text(g_home_hint, lang_text("Swipe up for notifications   Swipe down for status",
        "上滑通知栏   下滑状态栏"));
    set_label_font(g_home_hint, FONT_HINT);
    refresh_home_dashboard();
    refresh_home_visibility();
}

static void dash_set_bar(lv_obj_t *bar, uint8_t percent, uint32_t color)
{
    uint32_t width;

    if (bar == NULL) {
        return;
    }
    if (percent > 100U) {
        percent = 100U;
    }
    width = 8U + ((88U * percent) / 100U);
    lv_obj_set_width(bar, (int32_t)width);
    lv_obj_set_style_bg_color(bar, lv_color_hex(color), 0);
}

static void dash_set_bottom(uint32_t index, const char *title, const char *value, bool active)
{
    ui_theme_t theme = current_theme();

    if (index >= 4U || g_dash_bottom_card[index] == NULL) {
        return;
    }
    lv_label_set_text(g_dash_bottom_title[index], title);
    lv_label_set_text(g_dash_bottom_value[index], value);
    set_label_font(g_dash_bottom_title[index], FONT_CAPTION);
    set_label_font(g_dash_bottom_value[index], FONT_CAPTION);
    lv_obj_set_style_border_color(g_dash_bottom_card[index],
        lv_color_hex(active ? theme.accent : C_LINE), 0);
    lv_obj_set_style_border_width(g_dash_bottom_card[index], active ? 2 : 1, 0);
    lv_obj_set_style_bg_color(g_dash_bottom_card[index],
        lv_color_hex(active ? C_PANEL_ALT : C_PANEL_SOFT), 0);
}

static void refresh_home_dashboard(void)
{
    char time_buf[32];
    char date_buf[32];
    char buf[64];
    uint8_t temp_percent;
    uint8_t hum_percent;
    uint8_t pm_percent;
    uint8_t relay_on_count = 0;
    ui_theme_t theme = current_theme();
    bool status_active[4];
    const char *status_label[4] = {
        lang_text("WiFi", "无线"),
        lang_text("MQTT", "云端"),
        lang_text("BLE", "蓝牙"),
        lang_text("SD", "存储")
    };

    if (g_home_dashboard == NULL) {
        return;
    }

    format_clock(time_buf, sizeof(time_buf), date_buf, sizeof(date_buf));
    lv_label_set_text(g_dash_time, time_buf);
    set_label_font(g_dash_time, FONT_NUMERIC);

    status_active[0] = g_state.wifi_online;
    status_active[1] = g_state.sync_active || g_state.mqtt_configured;
    status_active[2] = g_state.ble_connected || g_state.ble_ready || g_state.heart_rate_online;
    status_active[3] = g_state.sd_ready || g_state.sd_storage_ready;
    for (uint32_t i = 0; i < 4U; i++) {
        lv_label_set_text(g_dash_status_label[i], status_label[i]);
        set_label_font(g_dash_status_label[i], FONT_CAPTION);
        lv_obj_set_style_bg_color(g_dash_status_dot[i],
            lv_color_hex(status_active[i] ? theme.accent : C_DIM2), 0);
        lv_obj_set_style_text_color(g_dash_status_label[i],
            lv_color_hex(status_active[i] ? C_TEXT : C_DIM2), 0);
    }

    for (uint32_t i = 0; i < UI_RELAY_COUNT; i++) {
        if ((g_state.appliance_relay_mask & (1U << i)) != 0U) {
            relay_on_count++;
        }
    }

    switch (g_dashboard_card_index % 4U) {
        case 0:
            lv_label_set_text(g_dash_card_title, lang_text("Environment Overview", "环境总览"));
            temp_percent = (uint8_t)((g_state.env_temperature_tenths > 400U) ? 100U :
                (g_state.env_temperature_tenths / 4U));
            hum_percent = (uint8_t)((g_state.env_humidity_tenths > 1000U) ? 100U :
                (g_state.env_humidity_tenths / 10U));
            pm_percent = (uint8_t)((g_state.pm25_ugm3 > 300U) ? 100U :
                (g_state.pm25_ugm3 / 3U));
            snprintf(buf, sizeof(buf), g_lang_cn ? "温度 %u.%uC" : "Temp %u.%uC", g_state.env_temperature_tenths / 10U,
                g_state.env_temperature_tenths % 10U);
            lv_label_set_text(g_dash_card_value[0], buf);
            snprintf(buf, sizeof(buf), g_lang_cn ? "湿度 %u.%u%%" : "Hum %u.%u%%", g_state.env_humidity_tenths / 10U,
                g_state.env_humidity_tenths % 10U);
            lv_label_set_text(g_dash_card_value[1], buf);
            snprintf(buf, sizeof(buf), "PM2.5 %u", g_state.pm25_ugm3);
            lv_label_set_text(g_dash_card_value[2], buf);
            dash_set_bar(g_dash_card_bar[0], temp_percent, C_ORANGE);
            dash_set_bar(g_dash_card_bar[1], hum_percent, C_CYAN);
            dash_set_bar(g_dash_card_bar[2], pm_percent, C_GREEN);
            break;
        case 1:
            lv_label_set_text(g_dash_card_title, lang_text("Lighting Status", "照明状态"));
            snprintf(buf, sizeof(buf), g_lang_cn ? "主灯 %u%%" : "Main %u%%", g_state.light_brightness);
            lv_label_set_text(g_dash_card_value[0], buf);
            snprintf(buf, sizeof(buf), g_lang_cn ? "色温 %u%%" : "CCT %u%%", g_state.light_cct_percent);
            lv_label_set_text(g_dash_card_value[1], buf);
            snprintf(buf, sizeof(buf), g_lang_cn ? "RGB %s 效果%u" : "RGB %s E%u",
                g_state.light_rgb_on ? lang_text("ON", "开启") : lang_text("OFF", "关闭"),
                g_state.light_rgb_effect);
            lv_label_set_text(g_dash_card_value[2], buf);
            dash_set_bar(g_dash_card_bar[0], (uint8_t)g_state.light_brightness, C_YELLOW);
            dash_set_bar(g_dash_card_bar[1], g_state.light_cct_percent, C_BLUE);
            dash_set_bar(g_dash_card_bar[2], g_state.light_rgb_brightness, theme.accent);
            break;
        case 2:
            lv_label_set_text(g_dash_card_title, lang_text("Security Status", "安防状态"));
            snprintf(buf, sizeof(buf), g_lang_cn ? "门窗 %s" : "Door %s",
                g_state.security_door_open ? lang_text("OPEN", "打开") : lang_text("SAFE", "正常"));
            lv_label_set_text(g_dash_card_value[0], buf);
            snprintf(buf, sizeof(buf), g_lang_cn ? "烟感 %s" : "Smoke %s",
                g_state.security_smoke_alarm ? lang_text("ALARM", "报警") : lang_text("OK", "正常"));
            lv_label_set_text(g_dash_card_value[1], buf);
            snprintf(buf, sizeof(buf), g_lang_cn ? "水浸 %s" : "Water %s",
                g_state.security_water_alarm ? lang_text("ALARM", "报警") : lang_text("OK", "正常"));
            lv_label_set_text(g_dash_card_value[2], buf);
            dash_set_bar(g_dash_card_bar[0], g_state.security_door_open ? 100U : 20U,
                g_state.security_door_open ? C_RED : C_GREEN);
            dash_set_bar(g_dash_card_bar[1], g_state.security_smoke_alarm ? 100U : 20U,
                g_state.security_smoke_alarm ? C_RED : C_GREEN);
            dash_set_bar(g_dash_card_bar[2], g_state.security_water_alarm ? 100U : 20U,
                g_state.security_water_alarm ? C_RED : C_GREEN);
            break;
        default:
            lv_label_set_text(g_dash_card_title, lang_text("Network Status", "网络状态"));
            snprintf(buf, sizeof(buf), "IP %s", g_state.wifi_ip_text != NULL ? g_state.wifi_ip_text : "0.0.0.0");
            lv_label_set_text(g_dash_card_value[0], buf);
            snprintf(buf, sizeof(buf), g_lang_cn ? "雷达 %s" : "Radar %s",
                g_state.radar_present ? lang_text("PRESENT", "在线") : lang_text("EMPTY", "空闲"));
            lv_label_set_text(g_dash_card_value[1], buf);
            snprintf(buf, sizeof(buf), g_lang_cn ? "节点 %u" : "Nodes %u", g_state.online_devices);
            lv_label_set_text(g_dash_card_value[2], buf);
            dash_set_bar(g_dash_card_bar[0], g_state.wifi_online ? 100U : 15U,
                g_state.wifi_online ? C_GREEN : C_DIM2);
            dash_set_bar(g_dash_card_bar[1], g_state.radar_present ? 100U : 25U,
                g_state.radar_present ? C_ORANGE : C_BLUE);
            dash_set_bar(g_dash_card_bar[2], (uint8_t)((g_state.online_devices > 4U) ? 100U :
                (g_state.online_devices * 25U)), theme.accent);
            break;
    }
    set_label_font(g_dash_card_title, FONT_BODY);
    for (uint32_t i = 0; i < 3U; i++) {
        set_label_font(g_dash_card_value[i], FONT_CAPTION);
    }

    for (uint32_t i = 0; i < 5U; i++) {
        bool active = (((uint32_t)g_dashboard_anim_phase + i) % 5U) < 2U;
        lv_obj_set_style_bg_color(g_dash_card_anim[i],
            lv_color_hex(active ? theme.accent : C_DIM2), 0);
    }

    snprintf(buf, sizeof(buf), "%s", g_state.light_online ? lang_text("online", "在线") : lang_text("offline", "离线"));
    dash_set_bottom(0, lang_text("Light", "照明"), buf, g_state.light_online);
    snprintf(buf, sizeof(buf), "%s", g_state.env_online ? lang_text("online", "在线") : lang_text("offline", "离线"));
    dash_set_bottom(1, lang_text("Env", "环境"), buf, g_state.env_online);
    snprintf(buf, sizeof(buf), g_lang_cn ? "R%u %s" : "R%u %s", relay_on_count,
        g_state.appliance_online ? lang_text("online", "在线") : lang_text("offline", "离线"));
    dash_set_bottom(2, lang_text("Appl", "家电"), buf, g_state.appliance_online);
    snprintf(buf, sizeof(buf), "%s", g_state.security_online ? lang_text("online", "在线") : lang_text("offline", "离线"));
    dash_set_bottom(3, lang_text("Safe", "安防"), buf, g_state.security_online);

    lv_label_set_text(g_dash_page_hint, lang_text("Swipe right: menu", "右滑返回菜单"));
    set_label_font(g_dash_page_hint, FONT_HINT);
    lv_obj_add_flag(g_dash_page_hint, LV_OBJ_FLAG_HIDDEN);
}

static void refresh_home_visibility(void)
{
    if (g_home_greeting != NULL) {
        if (g_home_view == HOME_VIEW_MENU) {
            lv_obj_clear_flag(g_home_greeting, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_home_greeting, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_home_subtitle != NULL) {
        if (g_home_view == HOME_VIEW_MENU) {
            lv_obj_clear_flag(g_home_subtitle, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_home_subtitle, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_home_hint != NULL) {
        lv_obj_add_flag(g_home_hint, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_home_list != NULL) {
        if (g_home_view == HOME_VIEW_MENU) {
            lv_obj_clear_flag(g_home_list, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_home_list, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_home_dashboard != NULL) {
        if (g_home_view == HOME_VIEW_DASHBOARD) {
            lv_obj_clear_flag(g_home_dashboard, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_home_dashboard, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void refresh_status_overlay(void)
{
    char time_buf[32];
    char date_buf[64];
    char value_buf[64];
    ui_theme_t theme = current_theme();
    bool ble_online = g_state.ble_ready || g_state.ble_connected || g_state.heart_rate_online;

    if (g_status_overlay == NULL) {
        return;
    }

    format_clock(time_buf, sizeof(time_buf), date_buf, sizeof(date_buf));
    lv_label_set_text(g_status_time, time_buf);
    lv_label_set_text(g_status_date, date_buf);
    set_label_font(g_status_date, FONT_BODY);

    lv_label_set_text(g_status_name[0], "SLE");
    lv_label_set_text(g_status_name[1], "BLE");
    lv_label_set_text(g_status_name[2], "WiFi");
    lv_label_set_text(g_status_name[3], lang_text("Devices", "设备"));
    for (uint32_t i = 0; i < 4; i++) {
        set_label_font(g_status_name[i], FONT_CAPTION);
        set_label_font(g_status_value[i], FONT_BODY);
    }

    lv_label_set_text(g_status_value[0],
        g_state.sle_online ? lang_text("Scanning", "扫描中") : lang_text("Idle", "空闲"));
    lv_label_set_text(g_status_value[1],
        ble_online ? lang_text("Watch", "手表") : lang_text("Waiting", "等待"));
    lv_label_set_text(g_status_value[1],
        g_state.heart_rate_online ? lang_text("Watch", "Watch") :
        g_state.ble_connected ? lang_text("Phone", "Phone") :
        g_state.ble_ready ? lang_text("Ready", "Ready") : lang_text("Off", "Off"));
    lv_label_set_text(g_status_value[2],
        g_state.wifi_online ? lang_text("MQTT", "云端") : lang_text("Offline", "离线"));
    snprintf(value_buf, sizeof(value_buf), g_lang_cn ? "%u 在线" : "%u online", g_state.online_devices);
    lv_label_set_text(g_status_value[3], value_buf);

    lv_obj_set_style_bg_color(g_status_dot[0], lv_color_hex(g_state.sle_online ? theme.accent : C_DIM2), 0);
    lv_obj_set_style_bg_color(g_status_dot[1], lv_color_hex(ble_online ? theme.accent : C_DIM2), 0);
    lv_obj_set_style_bg_color(g_status_dot[2], lv_color_hex(g_state.wifi_online ? theme.accent : C_DIM2), 0);
    lv_obj_set_style_bg_color(g_status_dot[3], lv_color_hex(g_state.online_devices > 0 ? theme.accent : C_DIM2), 0);
    lv_label_set_text(g_status_hint, lang_text("Swipe up or tap to close", "上滑或点击关闭"));
    set_label_font(g_status_hint, FONT_HINT);
}

static void refresh_notifications(void)
{
    char buf[128];
    int16_t temp = (int16_t)g_state.env_temperature_tenths;

    if (g_notif_overlay == NULL) {
        return;
    }

    lv_label_set_text(g_notif_title, lang_text("Notifications", "通知"));
    set_label_font(g_notif_title, FONT_BODY);

    snprintf(buf, sizeof(buf), "%s", g_state.status_text != NULL ? g_state.status_text : "Gateway ready");
    lv_label_set_text(g_notif_text[0], buf);
    lv_label_set_text(g_notif_time[0], "now");

    snprintf(buf, sizeof(buf), g_lang_cn ? "环境同步 %d.%dC  %u.%u%%" : "Env sync %d.%dC  %u.%u%%",
        temp / 10, temp >= 0 ? (temp % 10) : -(temp % 10),
        g_state.env_humidity_tenths / 10, g_state.env_humidity_tenths % 10);
    lv_label_set_text(g_notif_text[1], buf);
    lv_label_set_text(g_notif_time[1], "2m");

    if (g_state.heart_rate_online) {
        snprintf(buf, sizeof(buf), g_lang_cn ? "心率 %u bpm" : "Heart rate %u bpm", g_state.heart_rate_bpm);
    } else {
        snprintf(buf, sizeof(buf), "%s", lang_text("Heart monitor idle", "心率监听空闲"));
    }
    lv_label_set_text(g_notif_text[2], buf);
    lv_label_set_text(g_notif_time[2], "5m");

    snprintf(buf, sizeof(buf), g_lang_cn ? "继电器掩码 0x%02X" : "Relay mask 0x%02X", g_state.appliance_relay_mask);
    lv_label_set_text(g_notif_text[3], buf);
    lv_label_set_text(g_notif_time[3], "8m");

    for (uint32_t i = 0; i < UI_NOTIF_COUNT; i++) {
        set_label_font(g_notif_text[i], FONT_BODY);
        set_label_font(g_notif_time[i], FONT_CAPTION);
    }

    lv_label_set_text(g_notif_hint, lang_text("Swipe down or tap to close", "下滑或点击关闭"));
    set_label_font(g_notif_hint, FONT_HINT);
}

static void refresh_scene_page(void)
{
    const char *names_en[UI_SCENE_COUNT] = { "Home", "Away", "Sleep", "Movie" };
    const char *names_cn[UI_SCENE_COUNT] = { "回家", "离家", "睡眠", "观影" };
    const char *desc_en[UI_SCENE_COUNT] = {
        "Warm light 80%, strip on",
        "All lights and relays off",
        "Low warm light, quiet mode",
        "Dim light, blue-purple strip"
    };
    const char *desc_cn[UI_SCENE_COUNT] = {
        "暖光80%，灯带开启",
        "关闭灯光和继电器",
        "低亮暖光，静音提示",
        "低亮观影，蓝紫氛围"
    };

    if (g_page_scene == NULL) {
        return;
    }

    lv_label_set_text(g_scene_title, lang_text("Scenes", "场景模式"));
    set_label_font(g_scene_title, FONT_TITLE);
    lv_label_set_text(g_scene_status,
        g_state.scene_name != NULL ? g_state.scene_name : lang_text("Tap a scene to execute", "点击场景立即执行"));
    set_label_font(g_scene_status, FONT_BODY);

    for (uint32_t i = 0; i < UI_SCENE_COUNT; i++) {
        bool active = (g_state.scene_name != NULL &&
            (strcmp(g_state.scene_name, names_en[i]) == 0 || strcmp(g_state.scene_name, names_cn[i]) == 0));

        lv_label_set_text(g_scene_name[i], g_lang_cn ? names_cn[i] : names_en[i]);
        lv_label_set_text(g_scene_desc[i], g_lang_cn ? desc_cn[i] : desc_en[i]);
        set_label_font(g_scene_name[i], FONT_BODY);
        set_label_font(g_scene_desc[i], FONT_CAPTION);
        lv_obj_set_style_border_color(g_scene_card[i], lv_color_hex(active ? current_theme().accent : C_LINE), 0);
        lv_obj_set_style_bg_color(g_scene_card[i], lv_color_hex(active ? C_PANEL_ALT : C_PANEL), 0);
    }
}

static void refresh_lighting_page(void)
{
    char buf[96];

    if (g_page_lighting == NULL) {
        return;
    }

    lv_label_set_text(g_light_title, lang_text("Lighting", "照明控制"));
    set_label_font(g_light_title, FONT_TITLE);

    lv_label_set_text(g_light_status,
        g_state.light_online ? lang_text("SLE lighting node connected", "星闪灯光节点已连接")
                             : lang_text("Waiting for lighting node", "等待灯光节点上线"));
    set_label_font(g_light_status, FONT_BODY);

    lv_label_set_text(g_light_card_name[0], lang_text("Main Light", "主灯"));
    lv_label_set_text(g_light_card_name[1], lang_text("Ambient Strip", "氛围灯"));
    set_label_font(g_light_card_name[0], FONT_BODY);
    set_label_font(g_light_card_name[1], FONT_BODY);

    snprintf(buf, sizeof(buf), g_state.light_on ? lang_text("ON  %u%%", "开启  %u%%") : lang_text("OFF", "关闭"),
        (unsigned)g_state.light_brightness);
    lv_label_set_text(g_light_card_state[0], buf);
    snprintf(buf, sizeof(buf), g_state.light_rgb_on ? lang_text("ON  %u%%", "开启  %u%%") : lang_text("OFF", "关闭"),
        (unsigned)g_state.light_rgb_brightness);
    lv_label_set_text(g_light_card_state[1], buf);
    set_label_font(g_light_card_state[0], FONT_CAPTION);
    set_label_font(g_light_card_state[1], FONT_CAPTION);

    lv_obj_set_style_border_color(g_light_cards[0], lv_color_hex(g_state.light_on ? C_ORANGE : C_LINE), 0);
    lv_obj_set_style_border_color(g_light_cards[1], lv_color_hex(g_state.light_rgb_on ? C_YELLOW : C_LINE), 0);
    lv_obj_set_style_bg_color(g_light_cards[0], lv_color_hex(g_state.light_on ? C_PANEL_ALT : C_PANEL), 0);
    lv_obj_set_style_bg_color(g_light_cards[1], lv_color_hex(g_state.light_rgb_on ? C_PANEL_ALT : C_PANEL), 0);

    lv_label_set_text(g_light_brightness_label, lang_text("Brightness", "亮度"));
    lv_label_set_text(g_light_cct_label, lang_text("Color Temperature", "色温"));
    set_label_font(g_light_brightness_label, FONT_CAPTION);
    set_label_font(g_light_cct_label, FONT_CAPTION);

    lv_slider_set_value(g_light_slider_brightness, g_state.light_brightness, LV_ANIM_OFF);
    lv_slider_set_value(g_light_slider_cct, g_state.light_cct_percent, LV_ANIM_OFF);

    snprintf(buf, sizeof(buf), "%u%%", (unsigned)g_state.light_brightness);
    lv_label_set_text(g_light_brightness_value, buf);
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)g_state.light_cct_percent);
    lv_label_set_text(g_light_cct_value, buf);
    set_label_font(g_light_brightness_value, FONT_BODY);
    set_label_font(g_light_cct_value, FONT_BODY);

    lv_label_set_text(g_light_rgb_title, lang_text("WS2812 Ambient Strip", "WS2812 氛围灯带"));
    if (g_state.light_rgb_online) {
        snprintf(buf, sizeof(buf), g_lang_cn ? "30灯 %s 亮度%u%%" : "30 LEDs %s %u%%",
            g_state.light_rgb_on ? lang_text("ON", "开启") : lang_text("OFF", "关闭"),
            (unsigned)g_state.light_rgb_brightness);
    } else {
        snprintf(buf, sizeof(buf), "%s", lang_text("Waiting for strip state", "等待灯带状态"));
    }
    lv_label_set_text(g_light_rgb_status, buf);
    lv_label_set_text(g_light_rgb_power_text, g_state.light_rgb_on ? lang_text("OFF", "关闭") : lang_text("ON", "开启"));
    set_label_font(g_light_rgb_title, FONT_BODY);
    set_label_font(g_light_rgb_status, FONT_CAPTION);
    set_label_font(g_light_rgb_power_text, FONT_CAPTION);
    style_action_button(g_light_rgb_power_btn, g_state.light_rgb_on, true);

    lv_label_set_text(g_light_rgb_color_title, lang_text("Color Wheel", "色轮"));
    lv_label_set_text(g_light_rgb_effect_title, lang_text("Effects", "灯效"));
    set_label_font(g_light_rgb_color_title, FONT_HINT);
    set_label_font(g_light_rgb_effect_title, FONT_HINT);

    if (g_light_rgb_color_wheel != NULL) {
        lv_obj_set_style_opa(g_light_rgb_color_wheel, g_state.light_rgb_online ? LV_OPA_COVER : LV_OPA_60, 0);
    }
    if (g_light_rgb_color_preview != NULL) {
        bool active = g_state.light_rgb_on && g_state.light_rgb_effect == 0U;
        lv_obj_set_style_bg_color(g_light_rgb_color_preview,
            lv_color_make(g_state.light_rgb_r, g_state.light_rgb_g, g_state.light_rgb_b), 0);
        lv_obj_set_style_border_color(g_light_rgb_color_preview,
            lv_color_hex(active ? current_theme().accent : C_WHITE), 0);
        lv_obj_set_style_opa(g_light_rgb_color_preview, g_state.light_rgb_online ? LV_OPA_COVER : LV_OPA_60, 0);
    }

    for (uint32_t i = 0; i < UI_RGB_EFFECT_COUNT; i++) {
        bool active = g_state.light_rgb_on && g_state.light_rgb_effect == i;
        lv_label_set_text(g_light_rgb_effect_text[i],
            g_lang_cn ? g_ui_rgb_effects[i].name_cn : g_ui_rgb_effects[i].name_en);
        set_label_font(g_light_rgb_effect_text[i], FONT_HINT);
        lv_obj_set_style_border_color(g_light_rgb_effect_btn[i],
            lv_color_hex(active ? current_theme().accent : C_LINE), 0);
        lv_obj_set_style_border_width(g_light_rgb_effect_btn[i], active ? 2 : 1, 0);
        lv_obj_set_style_bg_color(g_light_rgb_effect_btn[i],
            lv_color_hex(active ? C_PANEL_ALT : C_PANEL), 0);
        lv_obj_set_style_opa(g_light_rgb_effect_btn[i], g_state.light_rgb_online ? LV_OPA_COVER : LV_OPA_60, 0);
    }
}

static void refresh_environment_page(void)
{
    char buf[64];
    int16_t temp = (int16_t)g_state.env_temperature_tenths;

    if (g_page_environment == NULL) {
        return;
    }

    lv_label_set_text(g_env_title, lang_text("Environment", "环境监测"));
    set_label_font(g_env_title, FONT_TITLE);

    snprintf(buf, sizeof(buf), "%d.%d", temp / 10, temp >= 0 ? (temp % 10) : -(temp % 10));
    lv_label_set_text(g_env_value[0], buf);
    lv_label_set_text(g_env_unit[0], "C");
    lv_label_set_text(g_env_label[0], lang_text("Temperature", "温度"));
    lv_label_set_text(g_env_status[0], lang_text("Stable", "稳定"));

    snprintf(buf, sizeof(buf), "%u", g_state.env_humidity_tenths / 10);
    lv_label_set_text(g_env_value[1], buf);
    lv_label_set_text(g_env_unit[1], "%");
    lv_label_set_text(g_env_label[1], lang_text("Humidity", "湿度"));
    lv_label_set_text(g_env_status[1], lang_text("Indoor", "室内"));

    snprintf(buf, sizeof(buf), "%u", g_state.env_light_lux);
    lv_label_set_text(g_env_value[2], buf);
    lv_label_set_text(g_env_unit[2], "lux");
    lv_label_set_text(g_env_label[2], lang_text("Light", "光照"));
    lv_label_set_text(g_env_status[2], lang_text("Live", "实时"));

    snprintf(buf, sizeof(buf), "%u", g_state.pm25_ugm3);
    lv_label_set_text(g_env_value[3], buf);
    lv_label_set_text(g_env_unit[3], "ug/m3");
    lv_label_set_text(g_env_label[3], "PM2.5");
    lv_label_set_text(g_env_status[3], g_state.pm25_ugm3 < 35 ? lang_text("Good", "良好") : lang_text("Notice", "注意"));

    snprintf(buf, sizeof(buf), "%u", g_state.uv_index);
    lv_label_set_text(g_env_value[4], buf);
    lv_label_set_text(g_env_unit[4], "UVI");
    lv_label_set_text(g_env_label[4], "UV");
    lv_label_set_text(g_env_status[4], g_state.uv_index < 3 ? lang_text("Low", "较低") : lang_text("Protect", "防护"));

    if (g_state.pressure_pa != 0) {
        snprintf(buf, sizeof(buf), "%ld", (long)(g_state.pressure_pa / 100));
    } else {
        snprintf(buf, sizeof(buf), "--");
    }
    lv_label_set_text(g_env_value[5], buf);
    lv_label_set_text(g_env_unit[5], "hPa");
    lv_label_set_text(g_env_label[5], lang_text("Pressure", "气压"));
    lv_label_set_text(g_env_status[5], "BMP180");

    snprintf(buf, sizeof(buf), "%u%%", (unsigned)g_state.battery_percent);
    lv_label_set_text(g_env_value[6], buf);
    lv_label_set_text(g_env_unit[6], "");
    lv_label_set_text(g_env_label[6], lang_text("Battery", "电量"));
    lv_label_set_text(g_env_status[6], lang_text("Gateway", "网关"));

    lv_label_set_text(g_env_value[7], "--");
    lv_label_set_text(g_env_unit[7], "ug/m3");
    lv_label_set_text(g_env_label[7], "PM10");
    lv_label_set_text(g_env_status[7], lang_text("Reserved", "预留"));

    snprintf(buf, sizeof(buf), "%s", g_state.env_online ? "ON" : "OFF");
    lv_label_set_text(g_env_value[8], buf);
    lv_label_set_text(g_env_unit[8], "");
    lv_label_set_text(g_env_label[8], lang_text("Node", "节点"));
    lv_label_set_text(g_env_status[8],
        g_state.env_online ? lang_text("Online", "在线") : lang_text("Offline", "离线"));

    for (uint32_t i = 0; i < UI_ENV_CARD_COUNT; i++) {
        set_label_font(g_env_value[i], FONT_NUMERIC);
        set_label_font(g_env_label[i], FONT_CAPTION);
        set_label_font(g_env_unit[i], FONT_CAPTION);
        set_label_font(g_env_status[i], FONT_HINT);
    }
}

static void refresh_appliance_page(void)
{
    char buf[128];
    uint8_t slot_mask;

    if (g_page_appliance == NULL) {
        return;
    }

    lv_label_set_text(g_app_title, lang_text("Appliances", "家电控制"));
    set_label_font(g_app_title, FONT_TITLE);

    for (uint32_t i = 0; i < UI_RELAY_COUNT; i++) {
        bool on = ((g_state.appliance_relay_mask & (1U << i)) != 0U);

        snprintf(buf, sizeof(buf), g_lang_cn ? "继电器 %u" : "Relay %u", (unsigned)(i + 1U));
        lv_label_set_text(g_app_card_name[i], buf);
        lv_label_set_text(g_app_card_state[i], on ? lang_text("ON", "开启") : lang_text("OFF", "关闭"));
        set_label_font(g_app_card_name[i], FONT_BODY);
        set_label_font(g_app_card_state[i], FONT_CAPTION);
        lv_obj_set_style_border_color(g_app_cards[i], lv_color_hex(on ? C_BLUE : C_LINE), 0);
        lv_obj_set_style_bg_color(g_app_cards[i], lv_color_hex(on ? C_PANEL_ALT : C_PANEL), 0);
    }

    lv_label_set_text(g_app_ir_title, lang_text("IR Remote", "红外遥控"));
    lv_label_set_text(g_app_ir_desc, g_state.appliance_ir_learning ?
        lang_text("Learning IR code, tap again to finish", "正在学习红外码，再点一次结束") :
        lang_text("Tap to enter IR learning or show saved code", "点击进入红外学习或查看已存码"));
    if (g_state.appliance_ir_learning) {
        lv_label_set_text(g_app_ir_status, lang_text("Learning", "学习中"));
    } else if (g_state.appliance_ir_code_len > 0) {
        snprintf(buf, sizeof(buf), g_lang_cn ? "已存 %uB" : "Saved %uB", g_state.appliance_ir_code_len);
        lv_label_set_text(g_app_ir_status, buf);
    } else {
        lv_label_set_text(g_app_ir_status, lang_text("Idle", "空闲"));
    }
    set_label_font(g_app_ir_title, FONT_BODY);
    set_label_font(g_app_ir_desc, FONT_CAPTION);
    set_label_font(g_app_ir_status, FONT_CAPTION);
    if (g_app_rs485_status != NULL) {
        lv_label_set_text(g_app_rs485_status,
            g_state.appliance_online ? "TX15/RX16 ready" : "Appliance offline");
        set_label_font(g_app_rs485_status, FONT_CAPTION);
    }
    if (g_app_rs485_btn_text != NULL) {
        lv_label_set_text(g_app_rs485_btn_text, "RS485 Test");
        set_label_font(g_app_rs485_btn_text, FONT_HINT);
    }

    slot_mask = g_state.appliance_ir_slot_mask;
    lv_label_set_text(g_app_ir_title, lang_text("IR Remote", "红外遥控"));
    lv_label_set_text(g_app_ir_desc, g_state.appliance_ir_learning ?
        lang_text("Point remote at receiver, press target key", "对准接收头，按遥控器按键") :
        lang_text("Each slot can learn and send one key", "每个槽位可学习并发送一个按键"));
    if (g_state.appliance_ir_learning) {
        snprintf(buf, sizeof(buf), g_lang_cn ? "学习 %u" : "Learning %u",
            (unsigned)(g_state.appliance_ir_active_slot + 1U));
        lv_label_set_text(g_app_ir_status, buf);
    } else if (slot_mask != 0U) {
        snprintf(buf, sizeof(buf), g_lang_cn ? "已存 0x%02X" : "Saved 0x%02X", slot_mask);
        lv_label_set_text(g_app_ir_status, buf);
    } else {
        lv_label_set_text(g_app_ir_status, lang_text("Idle", "空闲"));
    }

    for (uint32_t i = 0; i < UI_IR_SLOT_COUNT; i++) {
        bool learned = ((slot_mask & (uint8_t)(1U << i)) != 0U);
        bool active = g_state.appliance_ir_learning && g_state.appliance_ir_active_slot == i;
        uint32_t border = active ? C_ORANGE : (learned ? C_BLUE : C_LINE);
        uint32_t card_bg = active ? C_PANEL_ALT : C_PANEL_SOFT;

        snprintf(buf, sizeof(buf), g_lang_cn ? "IR %u" : "IR Slot %u", (unsigned)(i + 1U));
        lv_label_set_text(g_app_ir_slot_name[i], buf);
        if (active) {
            lv_label_set_text(g_app_ir_slot_state[i], lang_text("Learning", "学习中"));
        } else if (learned) {
            lv_label_set_text(g_app_ir_slot_state[i], lang_text("Saved", "已存"));
        } else {
            lv_label_set_text(g_app_ir_slot_state[i], lang_text("Empty", "空"));
        }
        lv_label_set_text(g_app_ir_learn_text[i], lang_text("Learn", "学习"));
        lv_label_set_text(g_app_ir_send_text[i], lang_text("Send", "发送"));

        set_label_font(g_app_ir_slot_name[i], FONT_CAPTION);
        set_label_font(g_app_ir_slot_state[i], FONT_HINT);
        set_label_font(g_app_ir_learn_text[i], FONT_HINT);
        set_label_font(g_app_ir_send_text[i], FONT_HINT);

        lv_obj_set_style_bg_color(g_app_ir_slot_card[i], lv_color_hex(card_bg), 0);
        lv_obj_set_style_border_color(g_app_ir_slot_card[i], lv_color_hex(border), 0);
        lv_obj_set_style_text_color(g_app_ir_slot_state[i],
            lv_color_hex(active ? C_ORANGE : (learned ? C_BLUE : C_DIM)), 0);
        style_action_button(g_app_ir_learn_btn[i], true, true);
        style_action_button(g_app_ir_send_btn[i], false, learned);
    }
}

static void refresh_security_page(void)
{
    const bool alarms[6] = {
        g_state.security_door_open,
        g_state.security_smoke_alarm,
        g_state.security_water_alarm,
        g_state.security_button_alarm,
        false,
        g_state.security_alarm_active,
    };
    const char *values_en[6];
    const char *values_cn[6];

    if (g_page_security == NULL) {
        return;
    }

    values_en[0] = g_state.security_door_open ? "Open" : "Closed";
    values_en[1] = g_state.security_smoke_alarm ? "Alarm" : "Normal";
    values_en[2] = g_state.security_water_alarm ? "Alarm" : "Dry";
    values_en[3] = g_state.security_button_alarm ? "Pressed" : "Idle";
    values_en[4] = g_state.security_armed ? "Armed" : "Disarmed";
    values_en[5] = g_state.security_alarm_active ? "Active" : "Clear";
    values_cn[0] = g_state.security_door_open ? "门开" : "门关";
    values_cn[1] = g_state.security_smoke_alarm ? "烟雾报警" : "正常";
    values_cn[2] = g_state.security_water_alarm ? "水浸报警" : "干燥";
    values_cn[3] = g_state.security_button_alarm ? "已按下" : "空闲";
    values_cn[4] = g_state.security_armed ? "已布防" : "已撤防";
    values_cn[5] = g_state.security_alarm_active ? "报警中" : "已解除";

    lv_label_set_text(g_security_title, lang_text("Security", "安防门窗"));
    set_label_font(g_security_title, FONT_TITLE);
    lv_label_set_text(g_security_summary,
        g_state.security_online ?
        (g_state.security_alarm_active ? lang_text("Security alarm active", "安防报警中") :
            lang_text("Security node online", "安防节点在线")) :
        lang_text("Security node offline", "安防节点离线"));
    set_label_font(g_security_summary, FONT_BODY);
    lv_obj_set_style_text_color(g_security_summary,
        lv_color_hex(g_state.security_alarm_active ? C_RED : (g_state.security_online ? C_GREEN : C_DIM)), 0);

    for (uint32_t i = 0; i < 6U; i++) {
        uint32_t color = alarms[i] ? C_RED : (g_state.security_online ? C_GREEN : C_DIM);

        lv_label_set_text(g_security_status_value[i], lang_text(values_en[i], values_cn[i]));
        set_label_font(g_security_status[i], FONT_CAPTION);
        set_label_font(g_security_status_value[i], FONT_BODY);
        lv_obj_set_style_text_color(g_security_status_value[i], lv_color_hex(color), 0);
    }
}

static void refresh_heart_page(void)
{
    char buf[96];
    uint8_t bpm = g_state.heart_rate_bpm == 0 ? 72 : g_state.heart_rate_bpm;

    if (g_page_heart == NULL) {
        return;
    }

    lv_label_set_text(g_heart_title, lang_text("Heart Rate", "心率监测"));
    set_label_font(g_heart_title, FONT_TITLE);

    if (g_state.heart_rate_online) {
        snprintf(buf, sizeof(buf), "%u", g_state.heart_rate_bpm);
        lv_label_set_text(g_heart_value, buf);
        lv_label_set_text(g_heart_status, lang_text("Connected", "已连接"));
        lv_label_set_text(g_heart_device, lang_text("BLE Watch", "BLE 手表"));
    } else {
        lv_label_set_text(g_heart_value, "--");
        lv_label_set_text(g_heart_status, lang_text("Searching", "搜索中"));
        lv_label_set_text(g_heart_device, lang_text("Waiting for device", "等待设备"));
    }
    set_label_font(g_heart_status, FONT_BODY);
    set_label_font(g_heart_device, FONT_CAPTION);

    snprintf(buf, sizeof(buf), "%u-%u bpm", 60U, 100U);
    lv_label_set_text(g_heart_range_value, buf);
    snprintf(buf, sizeof(buf), "%u bpm", bpm);
    lv_label_set_text(g_heart_avg_value, buf);
    snprintf(buf, sizeof(buf), "%d dBm", g_state.heart_rate_rssi);
    lv_label_set_text(g_heart_rssi_value, buf);
    set_label_font(g_heart_range_value, FONT_CAPTION);
    set_label_font(g_heart_avg_value, FONT_CAPTION);
    set_label_font(g_heart_rssi_value, FONT_CAPTION);
}

static void refresh_settings_page(void)
{
    char buf[128];
    ui_theme_t theme = current_theme();
    static const char *conn_names_en[UI_CONN_COUNT] = {
        "WiFi", "IP", "MQTT", "BLE", "Broker", "Time"
    };
    static const char *conn_names_cn[UI_CONN_COUNT] = {
        "WiFi", "IP地址", "MQTT", "BLE", "服务器", "时间同步"
    };
    static const char *action_names_en[UI_ACTION_COUNT] = {
        "SD Probe", "SD Test", "SD List", "PAJ Read", "PWM Tone", "Buzzer", "RGB LED", "Gesture Auto",
        "Theme SD", "Voice Test"
    };
    static const char *action_names_cn[UI_ACTION_COUNT] = {
        "SD检测", "SD测试", "SD目录", "手势读取", "PWM音频", "蜂鸣器", "三色灯", "手势自动", "SD主题", "语音测试"
    };

    if (g_page_settings == NULL) {
        return;
    }

    if (g_settings_title != NULL) {
        lv_label_set_text(g_settings_title, lang_text("Settings", "系统设置"));
        set_label_font(g_settings_title, FONT_TITLE);
    }
    if (g_settings_sec_theme != NULL) {
        lv_label_set_text(g_settings_sec_theme, lang_text("THEME", "主题"));
        set_label_font(g_settings_sec_theme, FONT_HINT);
    }
    if (g_settings_sec_lang != NULL) {
        lv_label_set_text(g_settings_sec_lang, lang_text("LANGUAGE", "语言"));
        set_label_font(g_settings_sec_lang, FONT_HINT);
    }
    if (g_settings_sec_conn != NULL) {
        lv_label_set_text(g_settings_sec_conn, lang_text("CONNECTIVITY", "连接"));
        set_label_font(g_settings_sec_conn, FONT_HINT);
    }
    if (g_settings_sec_display != NULL) {
        lv_label_set_text(g_settings_sec_display, lang_text("DISPLAY", "显示"));
        set_label_font(g_settings_sec_display, FONT_HINT);
    }
    if (g_settings_sec_actions != NULL) {
        lv_label_set_text(g_settings_sec_actions, lang_text("ACTIONS", "操作"));
        set_label_font(g_settings_sec_actions, FONT_HINT);
    }
    if (g_settings_theme_label != NULL) {
        lv_label_set_text(g_settings_theme_label, lang_text("Color Theme", "配色主题"));
        set_label_font(g_settings_theme_label, FONT_BODY);
    }
    if (g_settings_lang_label != NULL) {
        lv_label_set_text(g_settings_lang_label, lang_text("Language", "语言切换"));
        set_label_font(g_settings_lang_label, FONT_BODY);
    }
    if (g_display_brightness_name != NULL) {
        lv_label_set_text(g_display_brightness_name, lang_text("Brightness", "亮度"));
        set_label_font(g_display_brightness_name, FONT_BODY);
    }

    for (uint32_t i = 0; i < UI_THEME_COUNT; i++) {
        if (g_theme_dot[i] == NULL) {
            continue;
        }
        lv_obj_set_style_radius(g_theme_dot[i], 6, 0);
        lv_obj_set_style_border_width(g_theme_dot[i], (i == (uint32_t)g_theme) ? 2 : 0, 0);
        lv_obj_set_style_border_color(g_theme_dot[i], lv_color_hex(C_WHITE), 0);
        lv_obj_set_style_bg_opa(g_theme_dot[i], LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(g_theme_dot[i], lv_color_hex(g_themes[i].accent), 0);
    }

    if (g_lang_btn_en != NULL) {
        style_lang_button(g_lang_btn_en, !g_lang_cn);
    }
    if (g_lang_btn_cn != NULL) {
        style_lang_button(g_lang_btn_cn, g_lang_cn);
    }
    if (g_lang_btn_en_text != NULL) {
        lv_label_set_text(g_lang_btn_en_text, "EN");
        set_label_font(g_lang_btn_en_text, FONT_CAPTION);
    }
    if (g_lang_btn_cn_text != NULL) {
        lv_label_set_text(g_lang_btn_cn_text, "中");
        set_label_cn_font(g_lang_btn_cn_text, FONT_CAPTION);
    }

    for (uint32_t i = 0; i < UI_CONN_COUNT; i++) {
        if (g_conn_name[i] == NULL || g_conn_value[i] == NULL) {
            continue;
        }
        lv_label_set_text(g_conn_name[i], g_lang_cn ? conn_names_cn[i] : conn_names_en[i]);
        set_label_font(g_conn_name[i], FONT_BODY);
        set_label_font(g_conn_value[i], FONT_CAPTION);
    }
    if (g_conn_value[0] != NULL) {
        lv_label_set_text(g_conn_value[0],
            g_state.wifi_online ? (g_state.wifi_ssid_text != NULL ? g_state.wifi_ssid_text : lang_text("Connected", "已连接")) :
            (g_state.mqtt_configured ? lang_text("Configured", "已配置") : lang_text("Not configured", "未配置")));
    }
    if (g_conn_value[1] != NULL) {
        lv_label_set_text(g_conn_value[1],
            g_state.wifi_online && g_state.wifi_ip_text != NULL ? g_state.wifi_ip_text : "0.0.0.0");
    }
    if (g_conn_value[2] != NULL) {
        lv_label_set_text(g_conn_value[2],
            g_state.wifi_online ? lang_text("Online", "在线") :
            (g_state.mqtt_configured ? lang_text("Waiting WiFi", "等待WiFi") : lang_text("Offline", "离线")));
    }
    if (g_conn_value[3] != NULL) {
        lv_label_set_text(g_conn_value[3],
            g_state.ble_connected ? lang_text("Phone", "手机") :
            (g_state.ble_ready ? lang_text("Advertising", "广播中") : lang_text("Disabled", "关闭")));
    }
    if (g_conn_value[4] != NULL) {
        lv_label_set_text(g_conn_value[4],
            g_state.mqtt_broker_text != NULL ? g_state.mqtt_broker_text : lang_text("Not configured", "未配置"));
    }
    if (g_conn_value[5] != NULL) {
        lv_label_set_text(g_conn_value[5], gateway_time_status_text());
    }

    snprintf(buf, sizeof(buf), "%u%%", g_cfg_display_brightness);
    if (g_display_brightness_slider != NULL) {
        lv_slider_set_value(g_display_brightness_slider, g_cfg_display_brightness, LV_ANIM_OFF);
        style_slider(g_display_brightness_slider);
    }
    if (g_display_brightness_value != NULL) {
        lv_label_set_text(g_display_brightness_value, buf);
        set_label_font(g_display_brightness_value, FONT_BODY);
    }

    for (uint32_t i = 0; i < UI_ACTION_COUNT; i++) {
        bool active = true;
        bool primary;

        if (g_action_btn[i] == NULL || g_action_btn_text[i] == NULL) {
            continue;
        }
        lv_label_set_text(g_action_btn_text[i], g_lang_cn ? action_names_cn[i] : action_names_en[i]);
        set_label_font(g_action_btn_text[i], FONT_HINT);
        if (i == 8U) {
            active = g_state.sd_present || g_state.sd_ready;
        } else if (i == 9U) {
            active = (g_state.audio_pwm_ready || g_state.audio_pwm_active);
        } else if (i == 6U) {
            active = true;
        } else if (i == 7U) {
            active = g_state.gesture_auto_enabled;
        }
        primary = (i == 9U || i == 7U || i == 8U || i == 6U);
        style_action_button(g_action_btn[i], primary, active);
    }

    if (g_conn_value[0] != NULL) {
        lv_obj_set_style_text_color(g_conn_value[0], lv_color_hex(g_state.mqtt_configured ? theme.accent : C_DIM2), 0);
    }
    if (g_conn_value[1] != NULL) {
        lv_obj_set_style_text_color(g_conn_value[1], lv_color_hex(g_state.wifi_online ? theme.accent : C_DIM2), 0);
    }
    if (g_conn_value[2] != NULL) {
        lv_obj_set_style_text_color(g_conn_value[2], lv_color_hex(g_state.wifi_online ? theme.accent : C_DIM2), 0);
    }
    if (g_conn_value[3] != NULL) {
        lv_obj_set_style_text_color(g_conn_value[3], lv_color_hex(
            g_state.ble_connected ? theme.accent : (g_state.ble_ready ? C_BLUE : C_DIM2)), 0);
    }
    if (g_conn_value[4] != NULL) {
        lv_obj_set_style_text_color(g_conn_value[4], lv_color_hex(g_state.mqtt_configured ? C_BLUE : C_DIM2), 0);
    }
    if (g_conn_value[5] != NULL) {
        lv_obj_set_style_text_color(g_conn_value[5], lv_color_hex(gateway_time_is_synced() ? theme.accent : C_DIM2), 0);
    }
    lv_obj_set_style_border_color(g_page_settings, lv_color_hex(theme.bg_bottom), 0);
}

static void refresh_all(void)
{
    for (uint32_t i = 0; i < 9; i++) {
        lv_obj_t *page = page_from_id((gateway_page_id_t)i);
        if (page != NULL && (g_page_glow_a[i] != NULL || g_page_glow_b[i] != NULL)) {
            update_backdrop(page, g_page_glow_a[i], g_page_glow_b[i]);
        }
    }

    refresh_home();
    if (g_status_overlay_visible) {
        refresh_status_overlay();
    }
    if (g_notif_overlay_visible) {
        refresh_notifications();
    }
    refresh_scene_page();
    refresh_lighting_page();
    refresh_environment_page();
    refresh_appliance_page();
    refresh_security_page();
    refresh_heart_page();
    refresh_settings_page();
    refresh_visibility();
}

static void refresh_visible(void)
{
    lv_obj_t *page = page_from_id(g_current_page);
    uint32_t id = (uint32_t)normalize_page(g_current_page);

    if (page != NULL && id < 9U && (g_page_glow_a[id] != NULL || g_page_glow_b[id] != NULL)) {
        update_backdrop(page, g_page_glow_a[id], g_page_glow_b[id]);
    }

    refresh_home();
    if (g_status_overlay_visible) {
        refresh_status_overlay();
    }
    if (g_notif_overlay_visible) {
        refresh_notifications();
    }

    switch (normalize_page(g_current_page)) {
        case GATEWAY_PAGE_SCENE:
            refresh_scene_page();
            break;
        case GATEWAY_PAGE_LIGHTING:
            refresh_lighting_page();
            break;
        case GATEWAY_PAGE_ENVIRONMENT:
            refresh_environment_page();
            break;
        case GATEWAY_PAGE_APPLIANCE:
            refresh_appliance_page();
            break;
        case GATEWAY_PAGE_SECURITY:
            refresh_security_page();
            break;
        case GATEWAY_PAGE_HEART_RATE:
            refresh_heart_page();
            break;
        case GATEWAY_PAGE_PERIPHERALS:
            refresh_settings_page();
            break;
        case GATEWAY_PAGE_HOME:
        default:
            break;
    }

    refresh_visibility();
}

static void ui_timer_cb(lv_timer_t *timer)
{
    uint32_t i;
    uint32_t highlight;
    uint8_t bpm = g_state.heart_rate_bpm == 0 ? 72 : g_state.heart_rate_bpm;
    ui_theme_t theme = current_theme();
    static uint8_t dashboard_tick = 0;

    (void)timer;
    if (g_current_page == GATEWAY_PAGE_HOME && g_home_view == HOME_VIEW_DASHBOARD) {
        g_dashboard_anim_phase++;
        dashboard_tick++;
        if (dashboard_tick >= 14U) {
            dashboard_tick = 0;
            g_dashboard_card_index = (uint8_t)((g_dashboard_card_index + 1U) % 4U);
        }
        refresh_home_dashboard();
        if (g_ui_timer != NULL) {
            lv_timer_set_period(g_ui_timer, 250U);
        }
        return;
    }

    if (g_status_overlay_visible) {
        refresh_status_overlay();
    }

    if (g_current_page != GATEWAY_PAGE_HEART_RATE || g_page_heart == NULL) {
        if (g_ui_timer != NULL) {
            lv_timer_set_period(g_ui_timer, 1000U);
        }
        return;
    }
    g_heart_anim_phase = (uint8_t)((g_heart_anim_phase + 1U) % UI_HEART_BAR_COUNT);
    highlight = g_heart_anim_phase;

    for (i = 0; i < UI_HEART_BAR_COUNT; i++) {
        int32_t h = g_heart_pattern[(i + g_heart_anim_phase) % UI_HEART_BAR_COUNT];
        uint32_t color = (i == highlight || i == ((highlight + UI_HEART_BAR_COUNT - 1U) % UI_HEART_BAR_COUNT)) ?
            C_RED : 0x5F2A32;
        if (!g_state.heart_rate_online) {
            h = 6 + (int32_t)(i % 4U) * 2;
            color = 0x4A2330;
        }
        lv_obj_set_height(g_heart_bar[i], h);
        lv_obj_set_style_bg_color(g_heart_bar[i], lv_color_hex(color), 0);
    }

    lv_obj_set_style_text_color(g_heart_status,
        lv_color_hex(g_state.heart_rate_online ? C_GREEN : theme.accent), 0);
    if (g_state.heart_rate_online && bpm > 0U) {
        lv_timer_set_period(g_ui_timer, (uint32_t)(60000U / bpm / 2U));
    } else {
        lv_timer_set_period(g_ui_timer, 180U);
    }

    refresh_status_overlay();
}

void gateway_ui_create(lv_obj_t *parent)
{
    g_root = parent;
    lv_obj_remove_style_all(g_root);
    lv_obj_remove_flag(g_root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(g_root, lv_color_hex(C_BLACK), 0);
    lv_obj_set_style_bg_opa(g_root, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(g_root, root_gesture_event_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(g_root, root_press_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_root, root_release_event_cb, LV_EVENT_RELEASED, NULL);
    allow_bubble(g_root);

    create_home_page();
    create_status_overlay();
    create_notif_overlay();

    if (g_ui_timer == NULL) {
        g_ui_timer = lv_timer_create(ui_timer_cb, 180U, NULL);
    }

    g_current_page = GATEWAY_PAGE_HOME;
    refresh_all();
}

void gateway_ui_register_event_callback(gateway_ui_event_callback_t callback)
{
    g_event_cb = callback;
}

void gateway_ui_set_state(const gateway_ui_state_t *state)
{
    if (state == NULL) {
        return;
    }
    g_state = *state;
    g_light_main_on = g_state.light_on;
    refresh_visible();
}

void gateway_ui_get_state(gateway_ui_state_t *state)
{
    if (state == NULL) {
        return;
    }
    *state = g_state;
}

void gateway_ui_set_scene_name(const char *scene_name)
{
    g_state.scene_name = scene_name;
    refresh_visible();
}

void gateway_ui_set_status_text(const char *status_text)
{
    g_state.status_text = status_text;
    refresh_visible();
}

void gateway_ui_set_online_devices(uint8_t devices)
{
    g_state.online_devices = devices;
    refresh_visible();
}

void gateway_ui_set_alerts(uint8_t alerts)
{
    g_state.alerts = alerts;
    refresh_visible();
}

void gateway_ui_set_radar_present(bool present)
{
    g_state.radar_present = present;
    refresh_visible();
}

void gateway_ui_set_environment(uint16_t temp_tenths, uint16_t hum_tenths, uint16_t light_lux, uint16_t co2_ppm,
    uint16_t tvoc_ppb)
{
    g_state.env_temperature_tenths = temp_tenths;
    g_state.env_humidity_tenths = hum_tenths;
    g_state.env_light_lux = light_lux;
    g_state.co2_ppm = co2_ppm;
    g_state.tvoc_ppb = tvoc_ppb;
    refresh_visible();
}

void gateway_ui_set_heart_rate(uint8_t heart_rate_bpm, int8_t rssi, bool online)
{
    g_state.heart_rate_bpm = heart_rate_bpm;
    g_state.heart_rate_rssi = rssi;
    g_state.heart_rate_online = online;
    refresh_visible();
}

void gateway_ui_set_light_brightness(uint16_t brightness)
{
    g_state.light_brightness = brightness;
    refresh_visible();
}

void gateway_ui_set_peripherals(bool rgb_on, uint8_t red, uint8_t green, uint8_t blue, bool buzzer_busy,
    const char *last_key_text)
{
    g_state.rgb_on = rgb_on;
    g_state.rgb_r = red;
    g_state.rgb_g = green;
    g_state.rgb_b = blue;
    g_state.buzzer_busy = buzzer_busy;
    g_state.last_key_text = last_key_text;
    refresh_visible();
}

void gateway_ui_show_page(gateway_page_id_t page_id)
{
    show_page_internal(page_id);
}

gateway_page_id_t gateway_ui_get_current_page(void)
{
    return g_current_page;
}

void gateway_ui_home_toggle_dashboard(void)
{
    g_home_view = (g_home_view == HOME_VIEW_DASHBOARD) ? HOME_VIEW_MENU : HOME_VIEW_DASHBOARD;
    g_current_page = GATEWAY_PAGE_HOME;
    close_overlays();
    refresh_home();
    refresh_visibility();
}

void gateway_ui_home_show_menu(void)
{
    g_home_view = HOME_VIEW_MENU;
    g_current_page = GATEWAY_PAGE_HOME;
    close_overlays();
    refresh_home();
    refresh_visibility();
}

bool gateway_ui_home_is_dashboard(void)
{
    return g_home_view == HOME_VIEW_DASHBOARD;
}

void gateway_ui_show_status_overlay(void)
{
    open_status_overlay();
}

void gateway_ui_show_notifications(void)
{
    open_notif_overlay();
}
