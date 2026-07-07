#include "envir_display.h"

#include <stdio.h>

#include "../csrc/u8g2.h"

#define ENVIR_OLED_PAGE_COUNT        4U
#define ENVIR_OLED_PAGE_INTERVAL_MS  2500U
#define ENVIR_OLED_ANIM_INTERVAL_MS  250U
#define ENVIR_PM25_BAR_MAX_UGM3      150U

extern void u8g2_hw_init(void);
extern uint8_t u8g2_byte_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg, void *arg_ptr);
extern uint8_t u8g2_gpio_and_delay_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg, void *arg_ptr);

static u8g2_t g_u8g2;
static uint8_t g_ready = 0;
static envir_display_state_t g_state_cache;
static uint8_t g_display_page = 0;
static uint8_t g_anim_phase = 0;
static uint32_t g_page_elapsed_ms = 0;
static uint32_t g_anim_elapsed_ms = 0;
static bool g_display_dirty = true;

static uint8_t envir_display_clamp_percent(uint16_t value)
{
    return value > 100U ? 100U : (uint8_t)value;
}

static void envir_display_draw_bar(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t percent)
{
    uint8_t fill = (uint8_t)(((uint16_t)(w - 2U) * envir_display_clamp_percent(percent)) / 100U);

    u8g2_DrawFrame(&g_u8g2, x, y, w, h);
    if (fill > 0U) {
        u8g2_DrawBox(&g_u8g2, (uint8_t)(x + 1U), (uint8_t)(y + 1U), fill, (uint8_t)(h - 2U));
    }
}

static void envir_display_draw_header(const char *title)
{
    char line[24];
    uint8_t dot_x = (uint8_t)(76U + ((uint16_t)g_anim_phase * 3U));

    u8g2_SetFont(&g_u8g2, u8g2_font_6x10_tr);
    u8g2_DrawStr(&g_u8g2, 0, 9, title);
    (void)snprintf(line, sizeof(line), "%s", g_state_cache.sle_connected ? "SLE" : "WAIT");
    u8g2_DrawStr(&g_u8g2, 100, 9, line);
    u8g2_DrawBox(&g_u8g2, dot_x, 2, 2, 2);
    u8g2_DrawHLine(&g_u8g2, 0, 12, 128);
}

static void envir_display_draw_overview_page(void)
{
    char line[32];
    int16_t temp = g_state_cache.temperature_tenths;

    envir_display_draw_header("Env");
    (void)snprintf(line, sizeof(line), "Temp %d.%d C", temp / 10,
        temp >= 0 ? (temp % 10) : -(temp % 10));
    u8g2_DrawStr(&g_u8g2, 0, 27, line);
    envir_display_draw_bar(72, 17, 52, 10, envir_display_clamp_percent((uint16_t)((temp + 200) / 5)));

    (void)snprintf(line, sizeof(line), "Hum  %u.%u %%", g_state_cache.humidity_tenths / 10,
        g_state_cache.humidity_tenths % 10);
    u8g2_DrawStr(&g_u8g2, 0, 44, line);
    envir_display_draw_bar(72, 34, 52, 10, envir_display_clamp_percent(g_state_cache.humidity_tenths / 10));

    (void)snprintf(line, sizeof(line), "Lux %u", g_state_cache.light_lux);
    u8g2_DrawStr(&g_u8g2, 0, 62, line);
}

static void envir_display_draw_air_page(void)
{
    char line[32];

    envir_display_draw_header("Air");
    (void)snprintf(line, sizeof(line), "PM2.5:%u ug", g_state_cache.pm25_ugm3);
    u8g2_DrawStr(&g_u8g2, 0, 23, line);
    envir_display_draw_bar(0, 27, 124, 9,
        envir_display_clamp_percent((uint16_t)((g_state_cache.pm25_ugm3 * 100U) / ENVIR_PM25_BAR_MAX_UGM3)));

    (void)snprintf(line, sizeof(line), "UV index %u", g_state_cache.uv_index);
    u8g2_DrawStr(&g_u8g2, 0, 45, line);
    envir_display_draw_bar(0, 49, 124, 9,
        envir_display_clamp_percent((uint16_t)((g_state_cache.uv_index * 100U) / 11U)));

    u8g2_DrawStr(&g_u8g2, 0, 63, "PM10 reserved");
}

static void envir_display_draw_pressure_page(void)
{
    char line[32];

    envir_display_draw_header("Baro");
    if (g_state_cache.pressure_pa > 0) {
        (void)snprintf(line, sizeof(line), "%ld hPa", (long)(g_state_cache.pressure_pa / 100));
    } else {
        (void)snprintf(line, sizeof(line), "BMP180 waiting");
    }
    u8g2_DrawStr(&g_u8g2, 0, 30, line);

    (void)snprintf(line, sizeof(line), "Node %u %s", g_state_cache.node_addr,
        g_state_cache.sle_connected ? "online" : "offline");
    u8g2_DrawStr(&g_u8g2, 0, 48, line);

    (void)snprintf(line, sizeof(line), "%.20s", g_state_cache.status_text != NULL ? g_state_cache.status_text : "Idle");
    u8g2_DrawStr(&g_u8g2, 0, 62, line);
}

static void envir_display_draw_status_page(void)
{
    char line[32];
    uint8_t wave_x = (uint8_t)(8U + ((uint16_t)g_anim_phase * 16U));

    envir_display_draw_header("Sensors");
    u8g2_DrawFrame(&g_u8g2, 0, 19, 128, 18);
    u8g2_DrawBox(&g_u8g2, wave_x, 24, 10, 4);

    (void)snprintf(line, sizeof(line), "Addr:%u Link:%s", g_state_cache.node_addr,
        g_state_cache.sle_connected ? "ON" : "OFF");
    u8g2_DrawStr(&g_u8g2, 0, 47, line);
    u8g2_DrawStr(&g_u8g2, 0, 61, "DHT/BH/BMP/GUVA/DC01");
}

static void envir_display_render(void)
{
    if (!g_ready) {
        return;
    }

    u8g2_ClearBuffer(&g_u8g2);
    switch (g_display_page) {
        case 1:
            envir_display_draw_air_page();
            break;
        case 2:
            envir_display_draw_pressure_page();
            break;
        case 3:
            envir_display_draw_status_page();
            break;
        default:
            envir_display_draw_overview_page();
            break;
    }
    u8g2_SendBuffer(&g_u8g2);
    g_display_dirty = false;
}

void envir_display_init(void)
{
    u8g2_hw_init();
    u8g2_Setup_ssd1306_i2c_128x64_noname_f(&g_u8g2, U8G2_R0, u8g2_byte_cb, u8g2_gpio_and_delay_cb);
    u8g2_InitDisplay(&g_u8g2);
    u8g2_SetPowerSave(&g_u8g2, 0);
    g_ready = 1;
    g_display_dirty = true;
    envir_display_render();
}

void envir_display_update(const envir_display_state_t *state)
{
    if (!g_ready || state == NULL) {
        return;
    }

    g_state_cache = *state;
    g_display_dirty = true;
    envir_display_render();
}

void envir_display_tick(uint32_t elapsed_ms)
{
    if (!g_ready) {
        return;
    }

    g_page_elapsed_ms += elapsed_ms;
    g_anim_elapsed_ms += elapsed_ms;
    if (g_page_elapsed_ms >= ENVIR_OLED_PAGE_INTERVAL_MS) {
        g_page_elapsed_ms = 0;
        g_display_page = (uint8_t)((g_display_page + 1U) % ENVIR_OLED_PAGE_COUNT);
        g_display_dirty = true;
    }
    if (g_anim_elapsed_ms >= ENVIR_OLED_ANIM_INTERVAL_MS) {
        g_anim_elapsed_ms = 0;
        g_anim_phase = (uint8_t)((g_anim_phase + 1U) % 6U);
        g_display_dirty = true;
    }
    if (g_display_dirty) {
        envir_display_render();
    }
}
