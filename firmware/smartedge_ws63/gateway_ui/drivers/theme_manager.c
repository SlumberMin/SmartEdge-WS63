#include "theme_manager.h"

#include <stdio.h>
#include <string.h>

#include "gateway_latency.h"
#include "sd_fatfs.h"
#include "soc_osal.h"

#ifndef CONFIG_GATEWAY_SD_THEME_ENABLE
#define CONFIG_GATEWAY_SD_THEME_ENABLE 0
#endif

#define THEME_ACTIVE_PATH "0:/smartedge/theme/active/theme.json"
#define THEME_JSON_MAX_SIZE 768U

static theme_manager_config_t g_theme_cfg = {
    .name = "Built-in",
    .wallpaper = "",
    .bg_top = 0x0A0E1A,
    .bg_bottom = 0x15263B,
    .accent = 0x4A8CF6,
    .glow_a = 0x2A79E8,
    .glow_b = 0x8142F2,
    .panel = 0x142230,
    .text = 0xE7EDF5,
    .text_dim = 0x8D99AA,
    .motion = 1,
    .valid = false,
};

static char g_theme_status[96] = "Theme: built-in";
static char g_theme_json[THEME_JSON_MAX_SIZE + 1U];

static const char *theme_find_key(const char *json, const char *key)
{
    char pattern[40];

    if (json == NULL || key == NULL) {
        return NULL;
    }

    (void)snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    return strstr(json, pattern);
}

static bool theme_parse_string(const char *json, const char *key, char *out, uint32_t out_size)
{
    const char *p = theme_find_key(json, key);
    uint32_t i = 0;

    if (p == NULL || out == NULL || out_size == 0U) {
        return false;
    }

    p = strchr(p, ':');
    if (p == NULL) {
        return false;
    }
    p = strchr(p, '"');
    if (p == NULL) {
        return false;
    }
    p++;
    while (*p != '\0' && *p != '"' && i < out_size - 1U) {
        out[i++] = *p++;
    }
    out[i] = '\0';
    return i > 0U;
}

static uint8_t theme_hex_digit(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return (uint8_t)(ch - '0');
    }
    if (ch >= 'a' && ch <= 'f') {
        return (uint8_t)(ch - 'a' + 10);
    }
    if (ch >= 'A' && ch <= 'F') {
        return (uint8_t)(ch - 'A' + 10);
    }
    return 0xFF;
}

static bool theme_parse_hex_color(const char *json, const char *key, uint32_t *out)
{
    char value[16];
    uint32_t color = 0;
    uint32_t i;
    uint32_t start = 0;

    if (out == NULL || !theme_parse_string(json, key, value, sizeof(value))) {
        return false;
    }
    if (value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) {
        start = 2;
    }
    for (i = start; value[i] != '\0'; i++) {
        uint8_t digit = theme_hex_digit(value[i]);
        if (digit > 0x0F) {
            return false;
        }
        color = (color << 4) | digit;
    }
    *out = color & 0xFFFFFFU;
    return true;
}

static bool theme_parse_u8(const char *json, const char *key, uint8_t *out)
{
    const char *p = theme_find_key(json, key);
    uint32_t value = 0;

    if (p == NULL || out == NULL) {
        return false;
    }
    p = strchr(p, ':');
    if (p == NULL) {
        return false;
    }
    p++;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    while (*p >= '0' && *p <= '9') {
        value = (value * 10U) + (uint32_t)(*p - '0');
        p++;
    }
    if (value > 255U) {
        value = 255U;
    }
    *out = (uint8_t)value;
    return true;
}

errcode_t theme_manager_init(void)
{
#if CONFIG_GATEWAY_SD_THEME_ENABLE
    (void)snprintf(g_theme_status, sizeof(g_theme_status), "Theme: waiting SD");
#else
    (void)snprintf(g_theme_status, sizeof(g_theme_status), "Theme: disabled");
#endif
    return ERRCODE_SUCC;
}

errcode_t theme_manager_load_active(void)
{
#if CONFIG_GATEWAY_SD_THEME_ENABLE
    uint32_t start_ms = gateway_latency_now_ms();
    uint32_t read_len = 0;
    errcode_t ret;

    ret = sd_fatfs_mount();
    if (ret != ERRCODE_SUCC) {
        g_theme_cfg.valid = false;
        (void)snprintf(g_theme_status, sizeof(g_theme_status), "Theme: mount fail");
        osal_printk("[theme] mount fail status=\"%s\"\r\n", sd_fatfs_status_text());
        gateway_latency_trace("theme", "load", start_ms, "mount_fail");
        return ret;
    }

    ret = sd_fatfs_read_file(THEME_ACTIVE_PATH, (uint8_t *)g_theme_json, THEME_JSON_MAX_SIZE, &read_len);
    if (ret != ERRCODE_SUCC || read_len == 0U) {
        g_theme_cfg.valid = false;
        (void)snprintf(g_theme_status, sizeof(g_theme_status), "Theme: file missing");
        osal_printk("[theme] read fail ret=0x%x status=\"%s\"\r\n", ret, sd_fatfs_status_text());
        gateway_latency_trace("theme", "load", start_ms, "file_missing");
        return ret == ERRCODE_SUCC ? ERRCODE_FAIL : ret;
    }
    g_theme_json[read_len < THEME_JSON_MAX_SIZE ? read_len : THEME_JSON_MAX_SIZE] = '\0';

    (void)theme_parse_string(g_theme_json, "name", g_theme_cfg.name, sizeof(g_theme_cfg.name));
    (void)theme_parse_string(g_theme_json, "wallpaper", g_theme_cfg.wallpaper, sizeof(g_theme_cfg.wallpaper));
    (void)theme_parse_hex_color(g_theme_json, "bg_top", &g_theme_cfg.bg_top);
    (void)theme_parse_hex_color(g_theme_json, "bg_bottom", &g_theme_cfg.bg_bottom);
    (void)theme_parse_hex_color(g_theme_json, "accent", &g_theme_cfg.accent);
    (void)theme_parse_hex_color(g_theme_json, "glow_a", &g_theme_cfg.glow_a);
    (void)theme_parse_hex_color(g_theme_json, "glow_b", &g_theme_cfg.glow_b);
    (void)theme_parse_hex_color(g_theme_json, "panel", &g_theme_cfg.panel);
    (void)theme_parse_hex_color(g_theme_json, "text", &g_theme_cfg.text);
    (void)theme_parse_hex_color(g_theme_json, "text_dim", &g_theme_cfg.text_dim);
    (void)theme_parse_u8(g_theme_json, "motion", &g_theme_cfg.motion);
    g_theme_cfg.valid = true;

    (void)snprintf(g_theme_status, sizeof(g_theme_status), "Theme: %s", g_theme_cfg.name);
    osal_printk("[theme] loaded name=\"%s\" wallpaper=\"%s\" accent=0x%06lx\r\n",
        g_theme_cfg.name, g_theme_cfg.wallpaper, (unsigned long)g_theme_cfg.accent);
    gateway_latency_trace("theme", "load", start_ms, "ok");
    return ERRCODE_SUCC;
#else
    g_theme_cfg.valid = false;
    (void)snprintf(g_theme_status, sizeof(g_theme_status), "Theme: disabled");
    return ERRCODE_FAIL;
#endif
}

bool theme_manager_is_active_loaded(void)
{
    return g_theme_cfg.valid;
}

const theme_manager_config_t *theme_manager_get_active(void)
{
    return &g_theme_cfg;
}

const char *theme_manager_status_text(void)
{
    return g_theme_status;
}
