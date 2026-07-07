/**
 * @file   gateway_webserver.c
 * @brief  轻量HTTP服务器 — 内网浏览器控制
 *
 * 架构: 单任务单连接, 适合嵌入式低并发场景。
 * 内存: ~5KB (4KB任务栈 + 1KB请求缓冲)
 */

#include "gateway_webserver.h"
#include "gateway_frame.h"
#include "gateway_ui.h"
#include "sle_gateway.h"
#include "sd_card_probe.h"
#include "sd_fatfs.h"
#include "gesture_paj7620.h"
#include "audio_pwm.h"
#include "audio_voice.h"
#include "buzzer.h"
#include "tricolor_led.h"
#include "theme_manager.h"
#include "gateway_latency.h"
#include "soc_osal.h"
#include "lwip/sockets.h"
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define WEB_TASK_STACK_SIZE     0x1400
#define WEB_TASK_PRIO           22
#define WEB_RECV_BUF_SIZE       1024
#define WEB_DEFAULT_PORT        80
#define LIGHT_GROUP_ADDR        GATEWAY_ADDR_GROUP_LIGHTING
#define APPLIANCE_GROUP_ADDR    GATEWAY_ADDR_GROUP_APPLIANCE
#define BROADCAST_ADDR          GATEWAY_ADDR_BROADCAST
#define APPLIANCE_IR_SLOT_MAX   4
#define APPLIANCE_IR_LEARN_MODE 0x01
#define APPLIANCE_IR_SEND_MARK  0xF0

static int g_server_fd = -1;
static volatile uint8_t g_running = 0;
static uint16_t g_port = WEB_DEFAULT_PORT;

/* ── HTML ────────────────────────────────────────────────────────────── */
static const char HTML_PAGE[] =
    "<!DOCTYPE html><html><head>"
    "<meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>SmartEdge</title>"
    "<style>"
    "body{background:#0d1117;color:#c9d1d9;font-family:system-ui;margin:0;padding:16px}"
    "h2{text-align:center;margin:8px 0}"
    ".c{background:#161b22;border:1px solid #30363d;border-radius:12px;padding:14px;margin:8px 0}"
    ".row{display:flex;gap:8px;flex-wrap:wrap;justify-content:center}"
    ".b{background:#238636;color:#fff;border:none;padding:10px 18px;border-radius:8px;"
    "cursor:pointer;font-size:14px;min-width:60px}"
    ".b:active{background:#1a7f37}.b.off{background:#484f58}"
    ".s{-webkit-appearance:none;width:100%;height:8px;border-radius:4px;background:#30363d;"
    "outline:none;margin:8px 0}"
    ".grid{display:grid;grid-template-columns:1fr 1fr;gap:8px}"
    ".item{background:#21262d;border-radius:8px;padding:10px;text-align:center}"
    ".item .l{font-size:12px;color:#8b949e}.item .n{font-size:18px;font-weight:600}"
    "</style></head><body>"
    "<h2>SmartEdge</h2>"
    "<div class='c' id='st'>...</div>"
    "<div class='c'><b>照明</b>"
    "<div class='row' style='margin:8px 0'>"
    "<button class='b' onclick=\"api('/api/light','cmd=on')\">ON</button>"
    "<button class='b off' onclick=\"api('/api/light','cmd=off')\">OFF</button>"
    "</div>"
    "<label>Bright <span id='bv'>80</span>%</label>"
    "<input type='range' class='s' id='br' min='0' max='100' value='80'"
    " oninput=\"document.getElementById('bv').textContent=this.value\""
    " onchange=\"api('/api/light','cmd=bright&val='+this.value)\">"
    "<label>CCT <span id='cv'>50</span>%</label>"
    "<input type='range' class='s' id='ct' min='0' max='100' value='50'"
    " oninput=\"document.getElementById('cv').textContent=this.value\""
    " onchange=\"api('/api/light','cmd=cct&val='+this.value)\">"
    "</div>"
    "<div class='c'><b>WS2812</b><div class='row' style='margin:8px 0'>"
    "<button class='b' onclick=\"api('/api/rgb','on=1&r=255&g=180&b=80')\">Warm</button>"
    "<button class='b' onclick=\"api('/api/rgb','on=1&r=255&g=32&b=48')\">Red</button>"
    "<button class='b' onclick=\"api('/api/rgb','on=1&r=40&g=220&b=90')\">Green</button>"
    "<button class='b' onclick=\"api('/api/rgb','on=1&r=60&g=120&b=255')\">Blue</button>"
    "<button class='b off' onclick=\"api('/api/rgb','on=0')\">Off</button>"
    "</div></div>"
    "<div class='c'><b>Relay</b><div class='row' style='margin:8px 0'>"
    "<button class='b' onclick=\"api('/api/relay','ch=1&on=1')\">R1+</button>"
    "<button class='b off' onclick=\"api('/api/relay','ch=1&on=0')\">R1-</button>"
    "<button class='b' onclick=\"api('/api/relay','ch=2&on=1')\">R2+</button>"
    "<button class='b off' onclick=\"api('/api/relay','ch=2&on=0')\">R2-</button>"
    "<button class='b' onclick=\"api('/api/relay','ch=3&on=1')\">R3+</button>"
    "<button class='b off' onclick=\"api('/api/relay','ch=3&on=0')\">R3-</button>"
    "<button class='b' onclick=\"api('/api/relay','ch=4&on=1')\">R4+</button>"
    "<button class='b off' onclick=\"api('/api/relay','ch=4&on=0')\">R4-</button>"
    "</div></div>"
    "<div class='c'><b>Scene</b><div class='row' style='margin:8px 0'>"
    "<button class='b' onclick=\"api('/api/scene','id=1')\">Home</button>"
    "<button class='b' onclick=\"api('/api/scene','id=2')\">Away</button>"
    "<button class='b' onclick=\"api('/api/scene','id=3')\">Sleep</button>"
    "<button class='b' onclick=\"api('/api/scene','id=4')\">Movie</button>"
    "</div></div>"
    "<div class='c'><b>Resources</b><div class='row' style='margin:8px 0'>"
    "<button class='b' onclick=\"api('/api/theme','load=1')\">Load Theme</button>"
    "<button class='b' onclick=\"api('/api/voice','play=1&id=0')\">Voice Test</button>"
    "</div></div>"
    "<script>"
    "async function poll(){"
    " try{let r=await fetch('/api/status'),d=await r.json();"
    " let h='<div class=grid>';"
    " let items=[['Temp',d.temp+'C','g'],['Hum',d.hum+'%','b'],"
    " ['Light',d.lux+'lx','y'],['PM2.5',d.pm25+'ug','y'],"
    " ['UV',d.uv,'r'],['Pressure',Math.round(d.pressure/100)+'hPa','g']];"
    " items.forEach(i=>{h+='<div class=item><div class=l>'+i[0]"
    " +'</div><div class=n>'+i[1]+'</div></div>'});"
    " h+='</div>';document.getElementById('st').innerHTML=h;"
    " }catch(e){}}"
    "setInterval(poll,3000);poll();"
    "async function api(path,body){"
    " await fetch(path,{method:'POST',body:body});setTimeout(poll,500);}"
    "</script></body></html>";

/* ── 工具函数 ────────────────────────────────────────────────────────── */

static void http_reply(int fd, int code, const char *type, const char *body, int blen)
{
    char hdr[256];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d OK\r\nContent-Type: %s\r\nContent-Length: %d\r\n"
        "Connection: close\r\nAccess-Control-Allow-Origin: *\r\n\r\n",
        code, type, blen);
    send(fd, hdr, hlen, 0);
    if (blen > 0) send(fd, body, blen, 0);
}

static void http_reply_text(int fd, int code, const char *type, const char *body)
{
    http_reply(fd, code, type, body, (int)strlen(body));
}

static int q_get_int(const char *q, const char *k, int def)
{
    const char *p;
    char buf[16];
    size_t key_len;
    int i = 0;

    if (q == NULL || k == NULL || k[0] == '\0') {
        return def;
    }

    key_len = strlen(k);
    p = q;
    while ((p = strstr(p, k)) != NULL) {
        if ((p == q || p[-1] == '&') && p[key_len] == '=') {
            p += key_len + 1;
            while (*p != '\0' && *p != '&' && i < ((int)sizeof(buf) - 1)) {
                buf[i++] = *p++;
            }
            buf[i] = '\0';
            return atoi(buf);
        }
        p++;
    }

    return def;
}

/* ── API处理 ────────────────────────────────────────────────────────── */

static void api_status(int fd)
{
    gateway_ui_state_t s;
    const theme_manager_config_t *theme = theme_manager_get_active();
    gateway_ui_get_state(&s);
    static char j[1280];
    uint16_t temp_abs = s.env_temperature_tenths;
    uint16_t hum_abs = s.env_humidity_tenths;
    snprintf(j, sizeof(j),
        "{\"temp\":%u.%u,\"hum\":%u.%u,\"lux\":%u,"
        "\"pm25\":%u,\"pm10\":0,\"pm10_status\":\"reserved\","
        "\"uv\":%u,\"pressure\":%ld,"
        "\"radar_present\":%d,\"radar_target_count\":%u,\"radar_nearest_cm\":%d,"
        "\"light_on\":%d,\"brightness\":%u,\"cct\":%u,"
        "\"rgb_online\":%d,\"rgb_on\":%d,\"rgb_brightness\":%u,"
        "\"rgb_r\":%u,\"rgb_g\":%u,\"rgb_b\":%u,\"rgb_effect\":%u,"
        "\"sd_present\":%d,\"sd_ready\":%d,\"gesture_ready\":%d,\"gesture_last\":%u,"
        "\"sd_storage_ready\":%d,\"heart_rate_bpm\":%u,\"heart_rate_online\":%d,"
        "\"heart_rate_enabled\":%d,\"http_enabled\":%d,\"peripheral_test_enabled\":%d,"
        "\"audio_pwm_ready\":%d,\"audio_pwm_active\":%d,"
        "\"voice_ready\":%d,\"voice_active\":%d,\"voice_status\":\"%s\","
        "\"theme_loaded\":%d,\"theme_status\":\"%s\",\"theme_name\":\"%s\","
        "\"tricolor_on\":%d,\"tricolor_r\":%u,\"tricolor_g\":%u,\"tricolor_b\":%u,"
        "\"relay_mask\":%u,\"last_key\":%u,"
        "\"ir_len\":%u,\"appliance_ir_slot_mask\":%u,"
        "\"appliance_ir_active_slot\":%u,\"appliance_ir_learning\":%d,"
        "\"security_online\":%d,\"security_node_addr\":%u,"
        "\"security_door_open\":%d,\"security_water_alarm\":%d,"
        "\"security_smoke_alarm\":%d,\"security_button_alarm\":%d,"
        "\"security_armed\":%d,\"security_alarm_active\":%d,"
        "\"security_alarm_type\":%u,\"security_alarm_level\":%u}",
        temp_abs / 10U, temp_abs % 10U, hum_abs / 10U, hum_abs % 10U,
        s.env_light_lux,
        s.pm25_ugm3, s.uv_index, (long)s.pressure_pa,
        s.radar_present ? 1 : 0, s.radar_target_count, s.radar_nearest_cm,
        s.light_on ? 1 : 0, s.light_brightness, s.light_cct_percent,
        s.light_rgb_online ? 1 : 0, s.light_rgb_on ? 1 : 0, s.light_rgb_brightness,
        s.light_rgb_r, s.light_rgb_g, s.light_rgb_b, s.light_rgb_effect,
        s.sd_present ? 1 : 0, s.sd_ready ? 1 : 0,
        s.gesture_ready ? 1 : 0, s.gesture_last,
        s.sd_storage_ready ? 1 : 0, s.heart_rate_bpm, s.heart_rate_online ? 1 : 0,
        s.heart_rate_enabled ? 1 : 0, s.http_enabled ? 1 : 0, s.peripheral_test_enabled ? 1 : 0,
        s.audio_pwm_ready ? 1 : 0, s.audio_pwm_active ? 1 : 0,
        audio_voice_is_ready() ? 1 : 0, audio_voice_is_active() ? 1 : 0, audio_voice_status_text(),
        theme_manager_is_active_loaded() ? 1 : 0, theme_manager_status_text(),
        theme != NULL ? theme->name : "",
        s.rgb_on ? 1 : 0, s.rgb_r, s.rgb_g, s.rgb_b,
        s.appliance_relay_mask, s.appliance_last_local_key,
        s.appliance_ir_code_len, s.appliance_ir_slot_mask,
        s.appliance_ir_active_slot, s.appliance_ir_learning ? 1 : 0,
        s.security_online ? 1 : 0, s.security_node_addr,
        s.security_door_open ? 1 : 0, s.security_water_alarm ? 1 : 0,
        s.security_smoke_alarm ? 1 : 0, s.security_button_alarm ? 1 : 0,
        s.security_armed ? 1 : 0, s.security_alarm_active ? 1 : 0,
        s.security_alarm_type, s.security_alarm_level);
    http_reply(fd, 200, "application/json", j, (int)strlen(j));
}

static void api_light(const char *q)
{
    char cmd[16];
    int val;
    const char *p;
    if (q == NULL) {
        return;
    }
    p = strstr(q, "cmd=");
    if (!p) return;
    p += 4;
    int i = 0;
    while (p[i] && p[i] != '&' && i < 15) { cmd[i] = p[i]; i++; }
    cmd[i] = '\0';

    if (strcmp(cmd, "on") == 0) {
        uint8_t payload = 0xFF;
        sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_ON, &payload, 1);
    } else if (strcmp(cmd, "off") == 0) {
        sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_OFF, NULL, 0);
    } else if (strcmp(cmd, "bright") == 0) {
        val = q_get_int(q, "val", 80);
        uint8_t v = (uint8_t)val;
        sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_BRIGHTNESS, &v, 1);
    } else if (strcmp(cmd, "cct") == 0) {
        val = q_get_int(q, "val", 50);
        uint8_t v = (uint8_t)val;
        sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_LIGHT_CCT, &v, 1);
    }
}

static void api_relay(const char *q)
{
    int ch = q_get_int(q, "ch", 1);
    int on = q_get_int(q, "on", 0);

    if (ch < 1) {
        ch = 1;
    } else if (ch > 4) {
        ch = 4;
    }
    uint8_t payload[2] = {(uint8_t)ch, (uint8_t)(on ? 1 : 0)};
    sle_gateway_send_frame(APPLIANCE_GROUP_ADDR, GATEWAY_CMD_RELAY_CTRL, payload, 2);
}

static void api_ir_action(const char *cmd, const char *q)
{
    int slot;

    if (cmd == NULL || q == NULL) {
        return;
    }

    slot = q_get_int(q, "slot", 0);
    if (slot < 0) {
        slot = 0;
    }
    if (slot >= APPLIANCE_IR_SLOT_MAX) {
        slot = APPLIANCE_IR_SLOT_MAX - 1;
    }

    if (strcmp(cmd, "learn") == 0) {
        uint8_t payload[2] = { APPLIANCE_IR_LEARN_MODE, (uint8_t)slot };
        sle_gateway_send_frame(APPLIANCE_GROUP_ADDR, GATEWAY_CMD_PARAM_CONFIG, payload, sizeof(payload));
        osal_printk("[web] IR learn slot %d\r\n", slot + 1);
    } else if (strcmp(cmd, "send") == 0) {
        uint8_t payload[2] = { APPLIANCE_IR_SEND_MARK, (uint8_t)slot };
        sle_gateway_send_frame(APPLIANCE_GROUP_ADDR, GATEWAY_CMD_IR_SEND, payload, sizeof(payload));
        osal_printk("[web] IR send slot %d\r\n", slot + 1);
    }
}

static void api_ir(const char *q)
{
    char cmd[16];
    const char *p;
    int i = 0;

    if (q == NULL) {
        return;
    }

    p = strstr(q, "cmd=");
    if (p == NULL) {
        return;
    }
    p += 4;
    while (p[i] != '\0' && p[i] != '&' && i < ((int)sizeof(cmd) - 1)) {
        cmd[i] = p[i];
        i++;
    }
    cmd[i] = '\0';
    api_ir_action(cmd, q);
}

static void api_rgb(const char *q)
{
    uint8_t payload[6];
    int on = q_get_int(q, "on", 1);
    int brightness = q_get_int(q, "brightness", 80);
    int r = q_get_int(q, "r", 255);
    int g = q_get_int(q, "g", 180);
    int b = q_get_int(q, "b", 80);
    int effect = q_get_int(q, "effect", 0);

    if (brightness < 0) brightness = 0;
    if (brightness > 100) brightness = 100;
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    if (effect < 0) effect = 0;
    if (effect > 255) effect = 255;

    payload[0] = (uint8_t)(on ? 1 : 0);
    payload[1] = (uint8_t)brightness;
    payload[2] = (uint8_t)r;
    payload[3] = (uint8_t)g;
    payload[4] = (uint8_t)b;
    payload[5] = (uint8_t)effect;
    sle_gateway_send_frame(LIGHT_GROUP_ADDR, GATEWAY_CMD_WS2812_CTRL, payload, sizeof(payload));
}

static void api_scene(const char *q)
{
    int id = q_get_int(q, "id", 1);
    uint8_t v = (uint8_t)id;
    sle_gateway_send_frame(BROADCAST_ADDR, GATEWAY_CMD_SCENE_EXEC, &v, 1);
}

static void api_sd(int fd)
{
    char j[256];

    (void)sd_card_probe_once();
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    (void)sd_fatfs_mount();
#endif
    snprintf(j, sizeof(j),
        "{\"ok\":1,\"present\":%d,\"ready\":%d,\"status\":\"%s\","
        "\"fatfs_mounted\":%d,\"fatfs_status\":\"%s\"}",
        sd_card_is_present() ? 1 : 0,
        sd_card_is_ready() ? 1 : 0,
        sd_card_status_text(),
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
        sd_fatfs_is_mounted() ? 1 : 0,
        sd_fatfs_status_text()
#else
        0,
        "FatFs disabled"
#endif
    );
    http_reply(fd, 200, "application/json", j, (int)strlen(j));
}

static void api_sd_list(int fd)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    static char list[768];

    if (sd_fatfs_mount() != ERRCODE_SUCC ||
        sd_fatfs_list_root(list, sizeof(list)) != ERRCODE_SUCC) {
        http_reply_text(fd, 500, "text/plain;charset=utf-8", sd_fatfs_status_text());
        return;
    }
    if (list[0] == '\0') {
        http_reply_text(fd, 200, "text/plain;charset=utf-8", "(empty)\n");
        return;
    }
    http_reply(fd, 200, "text/plain;charset=utf-8", list, (int)strlen(list));
#else
    http_reply_text(fd, 500, "text/plain;charset=utf-8", "FatFs disabled");
#endif
}

static void api_sd_test(int fd)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    static uint8_t read_buf[64];
    const char *path = "0:/SDTEST.TXT";
    const char *text = "SmartEdge FatFs test\r\n";
    uint32_t read_len = 0;
    uint32_t size = 0;
    char j[192];
    errcode_t ret;

    ret = sd_fatfs_write_text(path, text);
    if (ret == ERRCODE_SUCC) {
        ret = sd_fatfs_read_file(path, read_buf, sizeof(read_buf) - 1U, &read_len);
    }
    if (ret == ERRCODE_SUCC) {
        read_buf[read_len] = '\0';
        ret = (memcmp(read_buf, text, strlen(text)) == 0) ? ERRCODE_SUCC : ERRCODE_FAIL;
    }
    (void)sd_fatfs_file_size(path, &size);
    snprintf(j, sizeof(j),
        "{\"ok\":%d,\"path\":\"%s\",\"size\":%lu,\"read_len\":%lu,\"status\":\"%s\"}",
        ret == ERRCODE_SUCC ? 1 : 0,
        path,
        (unsigned long)size,
        (unsigned long)read_len,
        sd_fatfs_status_text());
    http_reply(fd, ret == ERRCODE_SUCC ? 200 : 500, "application/json", j, (int)strlen(j));
#else
    http_reply_text(fd, 500, "application/json", "{\"ok\":0,\"status\":\"FatFs disabled\"}");
#endif
}

static void api_gesture(int fd)
{
    paj7620_gesture_t gesture = PAJ7620_GESTURE_NONE;
    errcode_t ret;
    char j[160];

    ret = paj7620_read_gesture(&gesture);
    snprintf(j, sizeof(j),
        "{\"ok\":%d,\"gesture\":%u,\"name\":\"%s\",\"ready\":%d,\"status\":\"%s\"}",
        ret == ERRCODE_SUCC ? 1 : 0,
        (unsigned int)gesture,
        paj7620_gesture_name(gesture),
        paj7620_is_ready() ? 1 : 0,
        paj7620_status_text());
    http_reply(fd, 200, "application/json", j, (int)strlen(j));
}

static void api_audio(const char *q, int fd)
{
    char j[128];
    int freq = q_get_int(q, "freq", 1200);
    int duration = q_get_int(q, "duration", 180);

    if (freq < 100) {
        freq = 100;
    } else if (freq > 5000) {
        freq = 5000;
    }
    if (duration < 20) {
        duration = 20;
    } else if (duration > 1000) {
        duration = 1000;
    }

    audio_pwm_play_test((uint16_t)freq, (uint16_t)duration);
    snprintf(j, sizeof(j),
        "{\"ok\":1,\"ready\":%d,\"active\":%d,\"status\":\"%s\"}",
        audio_pwm_is_ready() ? 1 : 0,
        audio_pwm_is_active() ? 1 : 0,
        audio_pwm_status_text());
    http_reply(fd, 200, "application/json", j, (int)strlen(j));
}

static void api_buzzer(const char *q, int fd)
{
    char j[96];
    int freq = q_get_int(q, "freq", 1500);
    int duration = q_get_int(q, "duration", 120);

    if (freq < 100) {
        freq = 100;
    } else if (freq > 5000) {
        freq = 5000;
    }
    if (duration < 20) {
        duration = 20;
    } else if (duration > 1000) {
        duration = 1000;
    }

    buzzer_beep((uint16_t)freq, (uint16_t)duration);
    snprintf(j, sizeof(j), "{\"ok\":1,\"busy\":%d}", buzzer_is_busy() ? 1 : 0);
    http_reply(fd, 200, "application/json", j, (int)strlen(j));
}

static void api_tricolor(const char *q, int fd)
{
    tricolor_led_color_t color;
    char j[128];
    int on = q_get_int(q, "on", 1);
    int r = q_get_int(q, "r", 80);
    int g = q_get_int(q, "g", 0);
    int b = q_get_int(q, "b", 0);

    if (r < 0) {
        r = 0;
    } else if (r > 255) {
        r = 255;
    }
    if (g < 0) {
        g = 0;
    } else if (g > 255) {
        g = 255;
    }
    if (b < 0) {
        b = 0;
    } else if (b > 255) {
        b = 255;
    }

    if (on) {
        tricolor_led_set_color((uint8_t)r, (uint8_t)g, (uint8_t)b);
        tricolor_led_turn_on();
    } else {
        tricolor_led_turn_off();
    }

    color = tricolor_led_get_color();
    snprintf(j, sizeof(j),
        "{\"ok\":1,\"on\":%d,\"r\":%u,\"g\":%u,\"b\":%u}",
        tricolor_led_is_on() ? 1 : 0,
        color.red, color.green, color.blue);
    http_reply(fd, 200, "application/json", j, (int)strlen(j));
}

/* ── 请求路由 ────────────────────────────────────────────────────────── */

static void api_theme(const char *q, int fd)
{
    static char j[512];
    const theme_manager_config_t *theme;
    errcode_t ret = ERRCODE_SUCC;
    bool load = false;

    if (q != NULL && (strstr(q, "action=load") != NULL || q_get_int(q, "load", 0) != 0)) {
        load = true;
    }
    if (load) {
        ret = theme_manager_load_active();
    }

    theme = theme_manager_get_active();
    snprintf(j, sizeof(j),
        "{\"ok\":%d,\"loaded\":%d,\"status\":\"%s\",\"name\":\"%s\","
        "\"wallpaper\":\"%s\",\"bg_top\":%lu,\"bg_bottom\":%lu,"
        "\"accent\":%lu,\"panel\":%lu,\"text\":%lu,\"motion\":%u}",
        ret == ERRCODE_SUCC ? 1 : 0,
        theme_manager_is_active_loaded() ? 1 : 0,
        theme_manager_status_text(),
        theme != NULL ? theme->name : "",
        theme != NULL ? theme->wallpaper : "",
        theme != NULL ? (unsigned long)theme->bg_top : 0UL,
        theme != NULL ? (unsigned long)theme->bg_bottom : 0UL,
        theme != NULL ? (unsigned long)theme->accent : 0UL,
        theme != NULL ? (unsigned long)theme->panel : 0UL,
        theme != NULL ? (unsigned long)theme->text : 0UL,
        theme != NULL ? theme->motion : 0U);
    http_reply(fd, ret == ERRCODE_SUCC ? 200 : 500, "application/json", j, (int)strlen(j));
}

static void api_voice(const char *q, int fd)
{
    char j[192];
    int id = q_get_int(q, "id", 0);
    errcode_t ret = ERRCODE_SUCC;
    bool play = false;

    if (id < 0) {
        id = 0;
    } else if (id >= AUDIO_VOICE_COUNT) {
        id = AUDIO_VOICE_COUNT - 1;
    }
    if (q != NULL && (strstr(q, "action=play") != NULL || strstr(q, "play=1") != NULL)) {
        play = true;
    }
    if (play) {
        ret = audio_voice_play((audio_voice_id_t)id);
    }

    snprintf(j, sizeof(j),
        "{\"ok\":%d,\"id\":%d,\"ready\":%d,\"active\":%d,\"status\":\"%s\"}",
        ret == ERRCODE_SUCC ? 1 : 0,
        id,
        audio_voice_is_ready() ? 1 : 0,
        audio_voice_is_active() ? 1 : 0,
        audio_voice_status_text());
    http_reply(fd, ret == ERRCODE_SUCC ? 200 : 500, "application/json", j, (int)strlen(j));
}

static void route(int fd, const char *buf)
{
    char method[8] = {0}, path[128] = {0};
    const char *body;
    const char *query = NULL;
    const char *params = NULL;
    char *query_mark;
    uint32_t start_ms = gateway_latency_now_ms();
    sscanf(buf, "%7s %127s", method, path);
    body = strstr(buf, "\r\n\r\n");
    if (body) body += 4;
    query_mark = strchr(path, '?');
    if (query_mark != NULL) {
        *query_mark = '\0';
        query = query_mark + 1;
    }
    params = (body != NULL && body[0] != '\0') ? body : query;

    if (strcmp(path, "/") == 0) {
        http_reply(fd, 200, "text/html;charset=utf-8", HTML_PAGE, (int)sizeof(HTML_PAGE) - 1);
    } else if (strcmp(path, "/api/status") == 0) {
        api_status(fd);
    } else if (strcmp(path, "/api/env") == 0) {
        api_status(fd);  /* 复用 */
    } else if (strcmp(path, "/api/light") == 0 && strcmp(method, "POST") == 0) {
        api_light(params);
        http_reply_text(fd, 200, "application/json", "{\"ok\":1}");
    } else if (strcmp(path, "/api/relay") == 0 && strcmp(method, "POST") == 0) {
        api_relay(params);
        http_reply_text(fd, 200, "application/json", "{\"ok\":1}");
    } else if (strcmp(path, "/api/ir") == 0 && strcmp(method, "POST") == 0) {
        api_ir(params);
        http_reply_text(fd, 200, "application/json", "{\"ok\":1}");
    } else if (strcmp(path, "/api/ir/learn") == 0 && strcmp(method, "POST") == 0) {
        api_ir_action("learn", params);
        http_reply_text(fd, 200, "application/json", "{\"ok\":1}");
    } else if (strcmp(path, "/api/ir/send") == 0 && strcmp(method, "POST") == 0) {
        api_ir_action("send", params);
        http_reply_text(fd, 200, "application/json", "{\"ok\":1}");
    } else if (strcmp(path, "/api/rgb") == 0 && strcmp(method, "POST") == 0) {
        api_rgb(params);
        http_reply_text(fd, 200, "application/json", "{\"ok\":1}");
    } else if (strcmp(path, "/api/scene") == 0 && strcmp(method, "POST") == 0) {
        api_scene(params);
        http_reply_text(fd, 200, "application/json", "{\"ok\":1}");
    } else if (strcmp(path, "/api/sd") == 0 && strcmp(method, "POST") == 0) {
        api_sd(fd);
    } else if (strcmp(path, "/api/sd/list") == 0) {
        api_sd_list(fd);
    } else if (strcmp(path, "/api/sd/test") == 0) {
        api_sd_test(fd);
    } else if (strcmp(path, "/api/gesture") == 0) {
        api_gesture(fd);
    } else if (strcmp(path, "/api/audio") == 0 && strcmp(method, "POST") == 0) {
        api_audio(params, fd);
    } else if (strcmp(path, "/api/buzzer") == 0 && strcmp(method, "POST") == 0) {
        api_buzzer(params, fd);
    } else if (strcmp(path, "/api/tricolor") == 0 && strcmp(method, "POST") == 0) {
        api_tricolor(params, fd);
    } else if (strcmp(path, "/api/theme") == 0) {
        api_theme(params, fd);
    } else if (strcmp(path, "/api/voice") == 0) {
        api_voice(params, fd);
    } else {
        http_reply_text(fd, 404, "application/json", "{\"err\":\"404\"}");
    }
    gateway_latency_trace("http", path, start_ms, method);
}

/* ── 服务器主循环 ────────────────────────────────────────────────────── */

static int web_task(const char *arg)
{
    struct sockaddr_in addr, cli;
    socklen_t alen;
    char *buf;
    int fd, cfd, n;
    int opt = 1;
    struct timeval tv = {5, 0};

    (void)arg;

    buf = (char *)osal_kmalloc(WEB_RECV_BUF_SIZE, OSAL_GFP_ATOMIC);
    if (!buf) return -1;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { osal_kfree(buf); return -1; }

    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(g_port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
        listen(fd, 1) < 0) {
        closesocket(fd); osal_kfree(buf); return -1;
    }

    g_server_fd = fd;
    g_running = 1;
    osal_printk("[web] http://0.0.0.0:%u\r\n", g_port);

    while (g_running) {
        alen = sizeof(cli);
        cfd = accept(fd, (struct sockaddr *)&cli, &alen);
        if (cfd < 0) { osal_msleep(100); continue; }
        setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        n = recv(cfd, buf, WEB_RECV_BUF_SIZE - 1, 0);
        if (n > 0) { buf[n] = '\0'; route(cfd, buf); }
        closesocket(cfd);
    }

    closesocket(fd);
    g_server_fd = -1;
    osal_kfree(buf);
    return 0;
}

errcode_t gateway_webserver_start(uint16_t port)
{
    osal_task *t = NULL;
    if (g_running) return ERRCODE_SUCC;
    g_port = port > 0 ? port : WEB_DEFAULT_PORT;
    osal_kthread_lock();
    t = osal_kthread_create((osal_kthread_handler)web_task, 0, "WebServer", WEB_TASK_STACK_SIZE);
    if (t) osal_kthread_set_priority(t, WEB_TASK_PRIO);
    osal_kthread_unlock();
    return t ? ERRCODE_SUCC : ERRCODE_FAIL;
}

void gateway_webserver_stop(void)
{
    g_running = 0;
    if (g_server_fd >= 0) { closesocket(g_server_fd); g_server_fd = -1; }
}
