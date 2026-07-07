#include "lighting_ctrl.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "../csrc/u8g2.h"
#include "gpio.h"
#include "hal_gpio.h"
#include "pinctrl.h"
#include "pwm.h"
#include "securec.h"
#include "soc_osal.h"
#include "platform_types.h"

#ifndef CONFIG_IICZM_COLD_LED_PIN
#define CONFIG_IICZM_COLD_LED_PIN 3
#endif
#ifndef CONFIG_IICZM_WARM_LED_PIN
#define CONFIG_IICZM_WARM_LED_PIN 1
#endif

/*
 * CCT protocol: 0=cold, 100=warm.
 * The current lighting PCB is wired with GPIO3 as cold PWM and GPIO1 as warm PWM,
 * so keep the protocol unchanged and fix the board-side channel mapping here.
 */
#define COLD_LED_PIN            CONFIG_IICZM_COLD_LED_PIN
#define WARM_LED_PIN            CONFIG_IICZM_WARM_LED_PIN
#define RELAY_PIN               4
#define PWM_CHANNEL_COLD        COLD_LED_PIN
#define PWM_CHANNEL_WARM        WARM_LED_PIN
#define PWM_GROUP_ID            0
#define PWM_RESOLUTION          100
#define RELAY_ACTIVE_LEVEL      GPIO_LEVEL_LOW
#define RELAY_INACTIVE_LEVEL    GPIO_LEVEL_HIGH
#define OLED_PAGE_COUNT         4U
#define OLED_PAGE_INTERVAL_MS   2500U
#define OLED_ANIM_INTERVAL_MS   250U

static u8g2_t g_u8g2;
static bool g_display_ready = false;
static bool g_pwm_ready = false;
static uint8_t g_display_page = 0;
static uint32_t g_display_page_elapsed_ms = 0;
static uint32_t g_display_anim_elapsed_ms = 0;
static uint8_t g_display_anim_phase = 0;
static bool g_display_dirty = true;
static lighting_ctrl_state_t g_state = {
    .power_on = false,
    .brightness_percent = 0,
    .cct_percent = 0,
    .cold_duty = 0,
    .warm_duty = 0,
    .relay_on = false,
};

extern void u8g2_hw_init(void);
extern uint8_t u8g2_byte_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg, void *arg_ptr);
extern uint8_t u8g2_gpio_and_delay_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg, void *arg_ptr);

static uint8_t clamp_percent(uint8_t value)
{
    return (value > 100U) ? 100U : value;
}

static gpio_level_t lighting_ctrl_relay_level(bool relay_on)
{
    return relay_on ? RELAY_ACTIVE_LEVEL : RELAY_INACTIVE_LEVEL;
}

static void lighting_ctrl_set_relay(bool relay_on)
{
    g_state.relay_on = relay_on;
    uapi_gpio_set_val(RELAY_PIN, lighting_ctrl_relay_level(relay_on));
}

static void lighting_ctrl_init_relay_gpio(void)
{
    uapi_pin_set_mode(RELAY_PIN, PIN_MODE_2);
    uapi_gpio_set_dir(RELAY_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(RELAY_PIN, lighting_ctrl_relay_level(g_state.relay_on));
}

static void lighting_ctrl_draw_bar(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t percent)
{
    uint8_t fill = (uint8_t)(((uint16_t)(w - 2U) * clamp_percent(percent)) / 100U);

    u8g2_DrawFrame(&g_u8g2, x, y, w, h);
    if (fill > 0U) {
        u8g2_DrawBox(&g_u8g2, (uint8_t)(x + 1U), (uint8_t)(y + 1U), fill, (uint8_t)(h - 2U));
    }
}

static void lighting_ctrl_draw_header(const char *title)
{
    char line[24];
    uint8_t dot_x = (uint8_t)(96U + ((uint16_t)g_display_anim_phase * 4U));

    u8g2_SetFont(&g_u8g2, u8g2_font_6x10_tf);
    u8g2_DrawStr(&g_u8g2, 0, 9, title);
    (void)snprintf(line, sizeof(line), "%s", g_state.power_on ? "ON" : "OFF");
    u8g2_DrawStr(&g_u8g2, 112, 9, line);
    u8g2_DrawBox(&g_u8g2, dot_x, 2, 2, 2);
    u8g2_DrawHLine(&g_u8g2, 0, 12, 128);
}

static void lighting_ctrl_draw_main_page(void)
{
    char line[28];

    lighting_ctrl_draw_header("Smart Light");
    (void)snprintf(line, sizeof(line), "Bri %3u%%", g_state.brightness_percent);
    u8g2_DrawStr(&g_u8g2, 0, 27, line);
    lighting_ctrl_draw_bar(58, 17, 66, 10, g_state.brightness_percent);

    (void)snprintf(line, sizeof(line), "CCT %3u%%", g_state.cct_percent);
    u8g2_DrawStr(&g_u8g2, 0, 44, line);
    lighting_ctrl_draw_bar(58, 34, 66, 10, g_state.cct_percent);

    (void)snprintf(line, sizeof(line), "Relay:%s", g_state.relay_on ? "ON" : "OFF");
    u8g2_DrawStr(&g_u8g2, 0, 62, line);
}

static void lighting_ctrl_draw_cct_page(void)
{
    char line[28];
    uint8_t cold_percent = (uint8_t)(100U - g_state.cct_percent);

    lighting_ctrl_draw_header("CCT Mixer");
    (void)snprintf(line, sizeof(line), "Cold %3u%%", cold_percent);
    u8g2_DrawStr(&g_u8g2, 0, 27, line);
    lighting_ctrl_draw_bar(64, 17, 60, 10, cold_percent);

    (void)snprintf(line, sizeof(line), "Warm %3u%%", g_state.cct_percent);
    u8g2_DrawStr(&g_u8g2, 0, 44, line);
    lighting_ctrl_draw_bar(64, 34, 60, 10, g_state.cct_percent);

    (void)snprintf(line, sizeof(line), "Target %u%% @ %u%%",
        g_state.brightness_percent, g_state.cct_percent);
    u8g2_DrawStr(&g_u8g2, 0, 62, line);
}

static void lighting_ctrl_draw_pwm_page(void)
{
    char line[28];

    lighting_ctrl_draw_header("PWM Output");
    (void)snprintf(line, sizeof(line), "CH%u C %3u", PWM_CHANNEL_COLD, g_state.cold_duty);
    u8g2_DrawStr(&g_u8g2, 0, 27, line);
    lighting_ctrl_draw_bar(64, 17, 60, 10, g_state.cold_duty);

    (void)snprintf(line, sizeof(line), "CH%u W %3u", PWM_CHANNEL_WARM, g_state.warm_duty);
    u8g2_DrawStr(&g_u8g2, 0, 44, line);
    lighting_ctrl_draw_bar(64, 34, 60, 10, g_state.warm_duty);

    u8g2_DrawStr(&g_u8g2, 0, 62, "Preload if available");
}

static void lighting_ctrl_draw_key_page(void)
{
    lighting_ctrl_draw_header("Key Help");
    u8g2_DrawStr(&g_u8g2, 0, 25, "K1 Main  L:All Off");
    u8g2_DrawStr(&g_u8g2, 0, 39, "K2 Bri   L:CCT");
    u8g2_DrawStr(&g_u8g2, 0, 53, "K3 RGB   L:Effect");
    u8g2_DrawStr(&g_u8g2, 0, 64, "Hold >= 0.9s");
}

static void lighting_ctrl_update_display(void)
{
    if (!g_display_ready) {
        return;
    }

    u8g2_ClearBuffer(&g_u8g2);
    switch (g_display_page) {
        case 1:
            lighting_ctrl_draw_cct_page();
            break;
        case 2:
            lighting_ctrl_draw_pwm_page();
            break;
        case 3:
            lighting_ctrl_draw_key_page();
            break;
        default:
            lighting_ctrl_draw_main_page();
            break;
    }
    u8g2_SendBuffer(&g_u8g2);
    g_display_dirty = false;
}

static void lighting_ctrl_apply_pwm(uint8_t cold_duty, uint8_t warm_duty)
{
    pwm_config_t cold_cfg = {
        (PWM_RESOLUTION - cold_duty) * 10,
        cold_duty * 10,
        0,
        0xFF,
        true
    };
    pwm_config_t warm_cfg = {
        (PWM_RESOLUTION - warm_duty) * 10,
        warm_duty * 10,
        0,
        0xFF,
        true
    };

    if (!g_pwm_ready) {
        return;
    }

#if defined(CONFIG_PWM_USING_V151) && defined(CONFIG_PWM_PRELOAD)
    if (uapi_pwm_config_preload(PWM_GROUP_ID, PWM_CHANNEL_COLD, &cold_cfg) != ERRCODE_SUCC) {
        (void)uapi_pwm_update_cfg(PWM_CHANNEL_COLD, &cold_cfg);
    }
    if (uapi_pwm_config_preload(PWM_GROUP_ID, PWM_CHANNEL_WARM, &warm_cfg) != ERRCODE_SUCC) {
        (void)uapi_pwm_update_cfg(PWM_CHANNEL_WARM, &warm_cfg);
    }
#else
    (void)uapi_pwm_update_cfg(PWM_CHANNEL_COLD, &cold_cfg);
    (void)uapi_pwm_update_cfg(PWM_CHANNEL_WARM, &warm_cfg);
#endif
    g_state.cold_duty = cold_duty;
    g_state.warm_duty = warm_duty;
}

static void lighting_ctrl_commit(void)
{
    uint16_t brightness;
    uint16_t warm;
    uint16_t cold;

    if (!g_state.power_on) {
        lighting_ctrl_apply_pwm(0, 0);
        lighting_ctrl_set_relay(false);
        lighting_ctrl_update_display();
        return;
    }

    brightness = g_state.brightness_percent;
    warm = ((uint16_t)brightness * g_state.cct_percent) / 100U;
    cold = brightness - warm;
    lighting_ctrl_apply_pwm((uint8_t)cold, (uint8_t)warm);
    lighting_ctrl_set_relay(true);
    lighting_ctrl_update_display();
}

errcode_t lighting_ctrl_init(void)
{
    pwm_config_t cold_cfg = {1000, 0, 0, 0xFF, true};
    pwm_config_t warm_cfg = {1000, 0, 0, 0xFF, true};
    uint8_t channels[2] = {PWM_CHANNEL_COLD, PWM_CHANNEL_WARM};

    u8g2_hw_init();
    u8g2_Setup_ssd1306_i2c_128x64_noname_f(&g_u8g2, U8G2_R0, u8g2_byte_cb, u8g2_gpio_and_delay_cb);
    u8g2_InitDisplay(&g_u8g2);
    u8g2_SetPowerSave(&g_u8g2, 0);
    g_display_ready = true;

    uapi_pin_set_mode(COLD_LED_PIN, PIN_MODE_1);
    uapi_pin_set_mode(WARM_LED_PIN, PIN_MODE_1);
    lighting_ctrl_init_relay_gpio();

    uapi_pwm_init();
    uapi_pwm_open(PWM_CHANNEL_COLD, &cold_cfg);
    uapi_pwm_open(PWM_CHANNEL_WARM, &warm_cfg);
#ifdef CONFIG_PWM_USING_V151
    uapi_pwm_set_group(PWM_GROUP_ID, channels, 2);
    uapi_pwm_start_group(PWM_GROUP_ID);
#else
    uapi_pwm_start(PWM_CHANNEL_COLD);
    uapi_pwm_start(PWM_CHANNEL_WARM);
#endif
    g_pwm_ready = true;

    lighting_ctrl_commit();
    return ERRCODE_SUCC;
}

errcode_t lighting_ctrl_set_power(bool on)
{
    g_state.power_on = on;
    lighting_ctrl_commit();
    return ERRCODE_SUCC;
}

errcode_t lighting_ctrl_set_brightness(uint8_t brightness_percent)
{
    g_state.brightness_percent = clamp_percent(brightness_percent);
    g_state.power_on = (g_state.brightness_percent > 0U);
    lighting_ctrl_commit();
    return ERRCODE_SUCC;
}

errcode_t lighting_ctrl_set_cct(uint8_t cct_percent)
{
    g_state.cct_percent = clamp_percent(cct_percent);
    lighting_ctrl_commit();
    return ERRCODE_SUCC;
}

errcode_t lighting_ctrl_set_brightness_cct(uint8_t brightness_percent, uint8_t cct_percent)
{
    g_state.brightness_percent = clamp_percent(brightness_percent);
    g_state.cct_percent = clamp_percent(cct_percent);
    g_state.power_on = (g_state.brightness_percent > 0U);
    lighting_ctrl_commit();
    return ERRCODE_SUCC;
}

void lighting_ctrl_display_tick(uint32_t elapsed_ms)
{
    if (!g_display_ready) {
        return;
    }

    g_display_page_elapsed_ms += elapsed_ms;
    g_display_anim_elapsed_ms += elapsed_ms;
    if (g_display_page_elapsed_ms >= OLED_PAGE_INTERVAL_MS) {
        g_display_page_elapsed_ms = 0;
        g_display_page = (uint8_t)((g_display_page + 1U) % OLED_PAGE_COUNT);
        g_display_dirty = true;
    }
    if (g_display_anim_elapsed_ms >= OLED_ANIM_INTERVAL_MS) {
        g_display_anim_elapsed_ms = 0;
        g_display_anim_phase = (uint8_t)((g_display_anim_phase + 1U) % 6U);
        g_display_dirty = true;
    }
    if (g_display_dirty) {
        lighting_ctrl_update_display();
    }
}

void lighting_ctrl_get_state(lighting_ctrl_state_t *state)
{
    if (state == NULL) {
        return;
    }

    (void)memcpy_s(state, sizeof(*state), &g_state, sizeof(g_state));
}
