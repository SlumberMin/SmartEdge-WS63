#include <stddef.h>
#include <stdbool.h>

#include "app_init.h"
#include "gateway_frame.h"
#include "gpio.h"
#include "lighting_ctrl.h"
#include "pinctrl.h"
#include "sle_light_node.h"
#include "soc_osal.h"
#include "tcxo.h"
#include "ws2812.h"

#define LIGHT_NODE_TASK_STACK_SIZE      0x2000
#define LIGHT_NODE_TASK_PRIORITY        26
#define LIGHT_NODE_ADDR                 0x01
#define LIGHT_NODE_POLL_MS              50
#define LIGHT_NODE_REPORT_MS            1500
#define LIGHT_NODE_KEY_DEBOUNCE_MS      80
#define LIGHT_NODE_KEY_LONG_PRESS_MS    900
#define LIGHT_NODE_BRIGHTNESS_LEVELS    5
#define LIGHT_NODE_CCT_LEVELS           3
#define LIGHT_NODE_EFFECT_LEVELS        6
#define WS2812_EFFECT_STATIC            0U
#define WS2812_EFFECT_RAINBOW           1U
#define WS2812_EFFECT_BREATHE           2U
#define WS2812_EFFECT_CHASE             3U
#define WS2812_EFFECT_FLOW              4U
#define WS2812_EFFECT_SPARKLE           5U

static uint8_t g_last_brightness = 80;
static uint8_t g_last_cct = 50;
static uint8_t g_rgb_on = 0;
static uint8_t g_rgb_brightness = 80;
static uint8_t g_rgb_r = 255;
static uint8_t g_rgb_g = 180;
static uint8_t g_rgb_b = 80;
static uint8_t g_rgb_effect = 0;
static bool g_ws2812_ready = false;
static uint16_t g_rgb_effect_step = 0;

static void light_node_apply_ws2812(void);
static void light_node_ws2812_effect_tick(void);
static void light_node_report_state(void);

#ifdef CONFIG_IICZM_KEY_ENABLE
typedef struct {
    uint8_t pin;
    bool pressed;
    uint32_t last_change_ms;
    uint32_t press_start_ms;
} light_node_key_t;

static light_node_key_t g_keys[] = {
    {CONFIG_IICZM_KEY1_PIN, false, 0, 0},
    {CONFIG_IICZM_KEY2_PIN, false, 0, 0},
    {CONFIG_IICZM_KEY3_PIN, false, 0, 0},
};

static const uint8_t g_brightness_levels[LIGHT_NODE_BRIGHTNESS_LEVELS] = {20, 40, 60, 80, 100};
static const uint8_t g_cct_levels[LIGHT_NODE_CCT_LEVELS] = {0, 50, 100};
static const uint8_t g_effect_levels[LIGHT_NODE_EFFECT_LEVELS] = {
    WS2812_EFFECT_STATIC,
    WS2812_EFFECT_RAINBOW,
    WS2812_EFFECT_BREATHE,
    WS2812_EFFECT_CHASE,
    WS2812_EFFECT_FLOW,
    WS2812_EFFECT_SPARKLE,
};
static const char *g_effect_names[LIGHT_NODE_EFFECT_LEVELS] = {
    "static",
    "rainbow",
    "breathe",
    "chase",
    "flow",
    "sparkle",
};

static uint32_t light_node_now_ms(void)
{
    return (uint32_t)uapi_tcxo_get_ms();
}

static void light_node_key_init(void)
{
    for (uint8_t i = 0; i < (uint8_t)(sizeof(g_keys) / sizeof(g_keys[0])); i++) {
        uapi_pin_set_mode(g_keys[i].pin, HAL_PIO_FUNC_GPIO);
        uapi_gpio_set_dir(g_keys[i].pin, GPIO_DIRECTION_INPUT);
        g_keys[i].pressed = (uapi_gpio_get_val(g_keys[i].pin) == GPIO_LEVEL_LOW);
        g_keys[i].last_change_ms = light_node_now_ms();
        g_keys[i].press_start_ms = g_keys[i].pressed ? g_keys[i].last_change_ms : 0;
        osal_printk("[light_node] key%u ready gpio=%u pressed=%u\r\n",
            (unsigned)(i + 1U), g_keys[i].pin, g_keys[i].pressed ? 1U : 0U);
    }
}

static void light_node_set_rgb_state(bool on, uint8_t brightness, uint8_t r, uint8_t g, uint8_t b, uint8_t effect)
{
    g_rgb_on = on ? 1U : 0U;
    g_rgb_brightness = brightness > 100U ? 100U : brightness;
    g_rgb_r = r;
    g_rgb_g = g;
    g_rgb_b = b;
    g_rgb_effect = effect > WS2812_EFFECT_SPARKLE ? WS2812_EFFECT_STATIC : effect;
    g_rgb_effect_step = 0;
    light_node_apply_ws2812();
}

static void light_node_restore_or_toggle_main(void)
{
    lighting_ctrl_state_t state;

    lighting_ctrl_get_state(&state);
    if (state.power_on) {
        if (state.brightness_percent > 0U) {
            g_last_brightness = state.brightness_percent;
        }
        g_last_cct = state.cct_percent;
        (void)lighting_ctrl_set_power(false);
        osal_printk("[light_node] key1 short: main off\r\n");
        return;
    }

    if (g_last_brightness == 0U) {
        g_last_brightness = 80U;
    }
    (void)lighting_ctrl_set_brightness_cct(g_last_brightness, g_last_cct);
    osal_printk("[light_node] key1 short: main on brightness=%u cct=%u\r\n",
        g_last_brightness, g_last_cct);
}

static void light_node_all_off_key(void)
{
    lighting_ctrl_state_t state;

    lighting_ctrl_get_state(&state);
    if (state.brightness_percent > 0U) {
        g_last_brightness = state.brightness_percent;
    }
    g_last_cct = state.cct_percent;
    (void)lighting_ctrl_set_power(false);
    light_node_set_rgb_state(false, g_rgb_brightness, g_rgb_r, g_rgb_g, g_rgb_b, g_rgb_effect);
    osal_printk("[light_node] key1 long: all lights off\r\n");
}

static void light_node_cycle_brightness_key(void)
{
    lighting_ctrl_state_t state;
    uint8_t next;
    uint8_t i;

    lighting_ctrl_get_state(&state);
    next = g_brightness_levels[0];
    for (i = 0; i < LIGHT_NODE_BRIGHTNESS_LEVELS; i++) {
        if (state.brightness_percent < g_brightness_levels[i]) {
            next = g_brightness_levels[i];
            break;
        }
        if (i == (LIGHT_NODE_BRIGHTNESS_LEVELS - 1U)) {
            next = g_brightness_levels[0];
        }
    }

    g_last_brightness = next;
    g_last_cct = state.cct_percent;
    (void)lighting_ctrl_set_brightness_cct(next, g_last_cct);
    osal_printk("[light_node] key2 short: brightness=%u cct=%u\r\n", next, g_last_cct);
}

static void light_node_cycle_cct_key(void)
{
    lighting_ctrl_state_t state;
    uint8_t next;
    uint8_t brightness;
    uint8_t i;

    lighting_ctrl_get_state(&state);
    next = g_cct_levels[0];
    for (i = 0; i < LIGHT_NODE_CCT_LEVELS; i++) {
        if (state.cct_percent < g_cct_levels[i]) {
            next = g_cct_levels[i];
            break;
        }
        if (i == (LIGHT_NODE_CCT_LEVELS - 1U)) {
            next = g_cct_levels[0];
        }
    }

    brightness = state.brightness_percent == 0U ? 80U : state.brightness_percent;
    g_last_brightness = brightness;
    g_last_cct = next;
    (void)lighting_ctrl_set_brightness_cct(brightness, next);
    osal_printk("[light_node] key2 long: cct=%u brightness=%u\r\n", next, brightness);
}

static void light_node_toggle_ws2812_key(void)
{
    if (g_rgb_on != 0U && g_rgb_brightness > 0U) {
        light_node_set_rgb_state(false, g_rgb_brightness, g_rgb_r, g_rgb_g, g_rgb_b, g_rgb_effect);
        osal_printk("[light_node] key3 short: ws2812 off\r\n");
        return;
    }

    if (g_rgb_brightness == 0U) {
        g_rgb_brightness = 70U;
    }
    if (g_rgb_r == 0U && g_rgb_g == 0U && g_rgb_b == 0U) {
        g_rgb_r = 255U;
        g_rgb_g = 180U;
        g_rgb_b = 80U;
    }
    light_node_set_rgb_state(true, g_rgb_brightness, g_rgb_r, g_rgb_g, g_rgb_b, g_rgb_effect);
    osal_printk("[light_node] key3 short: ws2812 on brightness=%u rgb=%u,%u,%u effect=%u\r\n",
        g_rgb_brightness, g_rgb_r, g_rgb_g, g_rgb_b, g_rgb_effect);
}

static void light_node_cycle_ws2812_effect_key(void)
{
    uint8_t next = WS2812_EFFECT_STATIC;
    const char *name = "static";

    for (uint8_t i = 0; i < LIGHT_NODE_EFFECT_LEVELS; i++) {
        if (g_rgb_effect < g_effect_levels[i]) {
            next = g_effect_levels[i];
            name = g_effect_names[i];
            break;
        }
        if (i == (LIGHT_NODE_EFFECT_LEVELS - 1U)) {
            next = g_effect_levels[0];
            name = g_effect_names[0];
        }
    }

    if (g_rgb_brightness == 0U) {
        g_rgb_brightness = 70U;
    }
    light_node_set_rgb_state(true, g_rgb_brightness, g_rgb_r, g_rgb_g, g_rgb_b, next);
    osal_printk("[light_node] key3 long: ws2812 effect=%s(%u)\r\n", name, next);
}

static void light_node_handle_key_event(uint8_t key_index, bool long_press)
{
    switch (key_index) {
        case 0:
            if (long_press) {
                light_node_all_off_key();
            } else {
                light_node_restore_or_toggle_main();
            }
            break;
        case 1:
            if (long_press) {
                light_node_cycle_cct_key();
            } else {
                light_node_cycle_brightness_key();
            }
            break;
        case 2:
            if (long_press) {
                light_node_cycle_ws2812_effect_key();
            } else {
                light_node_toggle_ws2812_key();
            }
            break;
        default:
            break;
    }
    light_node_report_state();
}

static void light_node_poll_keys(void)
{
    uint32_t now = light_node_now_ms();

    for (uint8_t i = 0; i < (uint8_t)(sizeof(g_keys) / sizeof(g_keys[0])); i++) {
        bool pressed = (uapi_gpio_get_val(g_keys[i].pin) == GPIO_LEVEL_LOW);
        if (pressed == g_keys[i].pressed) {
            continue;
        }
        if ((uint32_t)(now - g_keys[i].last_change_ms) < LIGHT_NODE_KEY_DEBOUNCE_MS) {
            continue;
        }
        g_keys[i].last_change_ms = now;
        g_keys[i].pressed = pressed;
        if (pressed) {
            g_keys[i].press_start_ms = now;
        } else {
            uint32_t press_ms = (uint32_t)(now - g_keys[i].press_start_ms);
            light_node_handle_key_event(i, press_ms >= LIGHT_NODE_KEY_LONG_PRESS_MS);
            g_keys[i].press_start_ms = 0;
        }
    }
}
#endif

static ws2812_color_t light_node_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    ws2812_color_t color;

    color.r = r;
    color.g = g;
    color.b = b;
    return color;
}

static ws2812_color_t light_node_wheel(uint8_t pos)
{
    if (pos < 85U) {
        return light_node_rgb((uint8_t)(255U - pos * 3U), (uint8_t)(pos * 3U), 0);
    }
    if (pos < 170U) {
        pos = (uint8_t)(pos - 85U);
        return light_node_rgb(0, (uint8_t)(255U - pos * 3U), (uint8_t)(pos * 3U));
    }
    pos = (uint8_t)(pos - 170U);
    return light_node_rgb((uint8_t)(pos * 3U), 0, (uint8_t)(255U - pos * 3U));
}

static void light_node_apply_ws2812(void)
{
#ifdef CONFIG_IICZM_WS2812_ENABLE
    ws2812_color_t color;
    uint8_t brightness;

    if (!g_ws2812_ready) {
        return;
    }

    if (g_rgb_on == 0U || g_rgb_brightness == 0U) {
        ws2812_clear_show();
        osal_printk("[light_node] ws2812 off\r\n");
        return;
    }

    brightness = (uint8_t)(((uint16_t)g_rgb_brightness * 255U) / 100U);
    color.g = g_rgb_g;
    color.r = g_rgb_r;
    color.b = g_rgb_b;
    ws2812_set_brightness(brightness);
    if (g_rgb_effect == WS2812_EFFECT_STATIC) {
        ws2812_fill(color);
        ws2812_show();
    } else {
        light_node_ws2812_effect_tick();
    }
    osal_printk("[light_node] ws2812 on brightness=%u rgb=%u,%u,%u effect=%u\r\n",
        g_rgb_brightness, g_rgb_r, g_rgb_g, g_rgb_b, g_rgb_effect);
#endif
}

static void light_node_ws2812_effect_tick(void)
{
#ifdef CONFIG_IICZM_WS2812_ENABLE
    uint8_t base_brightness;
    uint8_t brightness;
    ws2812_color_t base = light_node_rgb(g_rgb_r, g_rgb_g, g_rgb_b);

    if (!g_ws2812_ready || g_rgb_on == 0U || g_rgb_brightness == 0U) {
        return;
    }
    if (g_rgb_effect == WS2812_EFFECT_STATIC) {
        return;
    }

    base_brightness = (uint8_t)(((uint16_t)g_rgb_brightness * 255U) / 100U);
    brightness = base_brightness;
    if (g_rgb_effect == WS2812_EFFECT_BREATHE) {
        uint8_t phase = (uint8_t)(g_rgb_effect_step & 0x3FU);
        uint8_t wave = (phase < 32U) ? (uint8_t)(phase * 8U) : (uint8_t)((63U - phase) * 8U);
        brightness = (uint8_t)(((uint16_t)base_brightness * (uint16_t)(32U + wave)) / 287U);
    }
    ws2812_set_brightness(brightness);

    for (uint16_t i = 0; i < WS2812_LED_COUNT; i++) {
        ws2812_color_t color = WS2812_COLOR_OFF;

        switch (g_rgb_effect) {
            case WS2812_EFFECT_RAINBOW:
                color = light_node_wheel((uint8_t)(((uint32_t)i * 256U / WS2812_LED_COUNT) + g_rgb_effect_step));
                break;
            case WS2812_EFFECT_BREATHE:
                color = base;
                break;
            case WS2812_EFFECT_CHASE:
                if (((i + g_rgb_effect_step) % 6U) < 2U) {
                    color = base;
                }
                break;
            case WS2812_EFFECT_FLOW:
                color = light_node_wheel((uint8_t)((i * 12U) + (g_rgb_effect_step * 5U)));
                break;
            case WS2812_EFFECT_SPARKLE:
                if (((i * 17U + g_rgb_effect_step * 11U) % 29U) < 4U) {
                    color = base;
                } else if (((i + g_rgb_effect_step) % 13U) == 0U) {
                    color = light_node_wheel((uint8_t)(i * 23U + g_rgb_effect_step * 7U));
                }
                break;
            default:
                color = base;
                break;
        }
        ws2812_set_pixel(i, color);
    }

    ws2812_show();
    g_rgb_effect_step++;
#endif
}

static void light_node_report_state(void)
{
    lighting_ctrl_state_t state;
    light_node_state_packet_t packet;

    lighting_ctrl_get_state(&state);
    packet.brightness_percent = state.brightness_percent;
    packet.cct_percent = state.cct_percent;
    packet.relay_state = state.relay_on ? 1U : 0U;
    packet.rgb_on = g_rgb_on;
    packet.rgb_brightness = g_rgb_brightness;
    packet.rgb_r = g_rgb_r;
    packet.rgb_g = g_rgb_g;
    packet.rgb_b = g_rgb_b;
    packet.rgb_effect = g_rgb_effect;
    (void)sle_light_node_send_state(&packet);
}

static void light_node_handle_rx_frame(const gateway_frame_t *frame)
{
    uint8_t result = 0x00;

    if (frame == NULL) {
        return;
    }

    switch (frame->cmd) {
        case GATEWAY_CMD_LIGHT_ON:
            (void)lighting_ctrl_set_power(true);
            if (frame->payload_len >= 1 && frame->payload[0] == 0xFF) {
                (void)lighting_ctrl_set_brightness_cct(g_last_brightness, g_last_cct);
            }
            break;
        case GATEWAY_CMD_LIGHT_OFF:
            (void)lighting_ctrl_set_power(false);
            break;
        case GATEWAY_CMD_LIGHT_BRIGHTNESS:
            if (frame->payload_len < 1) {
                result = 0x02;
                break;
            }
            g_last_brightness = frame->payload[0];
            (void)lighting_ctrl_set_brightness(g_last_brightness);
            break;
        case GATEWAY_CMD_LIGHT_CCT:
            if (frame->payload_len >= 2) {
                g_last_cct = frame->payload[1];
            } else if (frame->payload_len >= 1) {
                g_last_cct = frame->payload[0];
            } else {
                result = 0x02;
                break;
            }
            (void)lighting_ctrl_set_cct(g_last_cct);
            break;
        case GATEWAY_CMD_SYNC_LIGHT_GROUP:
            if (frame->payload_len < 2) {
                result = 0x02;
                break;
            }
            g_last_brightness = frame->payload[0];
            g_last_cct = frame->payload[1];
            (void)lighting_ctrl_set_brightness_cct(g_last_brightness, g_last_cct);
            break;
        case GATEWAY_CMD_WS2812_CTRL:
            if (frame->payload_len < 6) {
                result = 0x02;
                break;
            }
            g_rgb_on = frame->payload[0] != 0U ? 1U : 0U;
            g_rgb_brightness = frame->payload[1] > 100U ? 100U : frame->payload[1];
            g_rgb_r = frame->payload[2];
            g_rgb_g = frame->payload[3];
            g_rgb_b = frame->payload[4];
            g_rgb_effect = frame->payload[5] > WS2812_EFFECT_SPARKLE ?
                WS2812_EFFECT_STATIC : frame->payload[5];
            g_rgb_effect_step = 0;
            osal_printk("[light_node] rx ws2812 on=%u brightness=%u rgb=%u,%u,%u effect=%u\r\n",
                g_rgb_on, g_rgb_brightness, g_rgb_r, g_rgb_g, g_rgb_b, g_rgb_effect);
            light_node_apply_ws2812();
            break;
        case GATEWAY_CMD_SENSOR_READ:
            light_node_report_state();
            return;
        case GATEWAY_CMD_REGISTER_ACK:
        case GATEWAY_CMD_COMMON_ACK:
            return;
        default:
            result = 0x02;
            break;
    }

    (void)sle_light_node_send_ack(frame->cmd, result);
    light_node_report_state();
}

static void *light_node_task(const char *arg)
{
    (void)arg;

    (void)lighting_ctrl_init();
#ifdef CONFIG_IICZM_KEY_ENABLE
    light_node_key_init();
#endif
#ifdef CONFIG_IICZM_WS2812_ENABLE
    if (ws2812_init(CONFIG_IICZM_WS2812_DATA_PIN) == ERRCODE_SUCC) {
        g_ws2812_ready = true;
        light_node_apply_ws2812();
        osal_printk("[light_node] WS2812 ready pin=%u mode=GRB24\r\n", CONFIG_IICZM_WS2812_DATA_PIN);
    } else {
        osal_printk("[light_node] WS2812 init failed\r\n");
    }
#endif
    sle_light_node_register_rx_callback(light_node_handle_rx_frame);
    (void)sle_light_node_init(LIGHT_NODE_ADDR, "light_node");

    uint32_t elapsed_ms = 0;
    while (1) {
#ifdef CONFIG_IICZM_KEY_ENABLE
        light_node_poll_keys();
#endif
        elapsed_ms += LIGHT_NODE_POLL_MS;
        if (elapsed_ms >= LIGHT_NODE_REPORT_MS && sle_light_node_is_connected()) {
            (void)sle_light_node_send_register();
            (void)sle_light_node_send_heartbeat(100);
            light_node_report_state();
            elapsed_ms = 0;
        }
        lighting_ctrl_display_tick(LIGHT_NODE_POLL_MS);
        light_node_ws2812_effect_tick();
        osal_msleep(LIGHT_NODE_POLL_MS);
    }

    return NULL;
}

static void light_node_entry(void)
{
    osal_task *task_handle = NULL;

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)light_node_task, 0,
        "LightNodeTask", LIGHT_NODE_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        osal_kthread_set_priority(task_handle, LIGHT_NODE_TASK_PRIORITY);
    }
    osal_kthread_unlock();
}

app_run(light_node_entry);
