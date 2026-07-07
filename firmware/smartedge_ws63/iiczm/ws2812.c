/**
 * @file   ws2812.c
 * @brief  WS2812B RGB strip driver for the lighting node.
 *
 * WS2812B uses a strict single-wire protocol. The normal uapi_gpio_set_val()
 * path is too slow for per-bit edges because it enters HAL and locks IRQ every
 * time. This driver caches the GPIO set/clear registers and writes them
 * directly while interrupts are locked for the frame.
 */

#include "ws2812.h"

#include <stdbool.h>

#include "errcode.h"
#include "gpio.h"
#include "hal_gpio_v150.h"
#include "los_hwi.h"
#include "pinctrl.h"
#include "tcxo.h"

#define WS2812_T0H_NOP      60
#define WS2812_T0L_NOP      140
#define WS2812_T1H_NOP      140
#define WS2812_T1L_NOP      60
#define WS2812_RESET_US     180
#define WS2812_FULL_SCALE   255U
#define WS2812_OFF_REPEAT   4U
#define WS2812_BYTES_PER_PIXEL 3U

#define WS2812_FAST_TEXT    __attribute__((section(".patch.text.on.sram")))

static uint8_t g_data_pin = 8;
static uint8_t g_brightness = 255;
static ws2812_color_t g_pixels[WS2812_LED_COUNT];
static uint8_t g_tx_buf[WS2812_LED_COUNT * WS2812_BYTES_PER_PIXEL];
static volatile gpio_group_regs_t *g_gpio_regs = NULL;
static uint32_t g_gpio_mask = 0;

#define WS2812_NOPS_60() __asm__ volatile( \
    ".rept 60\n\t"                         \
    "nop\n\t"                              \
    ".endr\n\t"                            \
    ::: "memory")

#define WS2812_NOPS_140() __asm__ volatile( \
    ".rept 140\n\t"                         \
    "nop\n\t"                              \
    ".endr\n\t"                            \
    ::: "memory")

static inline __attribute__((always_inline)) void ws2812_delay_t0h(void)
{
    (void)WS2812_T0H_NOP;
    WS2812_NOPS_60();
}

static inline __attribute__((always_inline)) void ws2812_delay_t0l(void)
{
    (void)WS2812_T0L_NOP;
    WS2812_NOPS_140();
}

static inline __attribute__((always_inline)) void ws2812_delay_t1h(void)
{
    (void)WS2812_T1H_NOP;
    WS2812_NOPS_140();
}

static inline __attribute__((always_inline)) void ws2812_delay_t1l(void)
{
    (void)WS2812_T1L_NOP;
    WS2812_NOPS_60();
}

static inline __attribute__((always_inline)) void ws2812_gpio_high(volatile gpio_group_regs_t *regs, uint32_t mask)
{
    regs->gpio_data_set = mask;
}

static inline __attribute__((always_inline)) void ws2812_gpio_low(volatile gpio_group_regs_t *regs, uint32_t mask)
{
    regs->gpio_data_clr = mask;
}

static inline __attribute__((always_inline)) uint8_t ws2812_scale(uint8_t value)
{
    return (uint8_t)(((uint16_t)value * (uint16_t)g_brightness) / WS2812_FULL_SCALE);
}

static void ws2812_build_tx_buffer(void)
{
    uint16_t i;
    uint16_t out = 0;

    for (i = 0; i < WS2812_LED_COUNT; i++) {
        g_tx_buf[out++] = ws2812_scale(g_pixels[i].g);
        g_tx_buf[out++] = ws2812_scale(g_pixels[i].r);
        g_tx_buf[out++] = ws2812_scale(g_pixels[i].b);
    }
}

static inline __attribute__((always_inline)) void ws2812_send_bit(volatile gpio_group_regs_t *regs, uint32_t mask,
    uint8_t bit)
{
    ws2812_gpio_high(regs, mask);
    if (bit != 0U) {
        ws2812_delay_t1h();
        ws2812_gpio_low(regs, mask);
        ws2812_delay_t1l();
    } else {
        ws2812_delay_t0h();
        ws2812_gpio_low(regs, mask);
        ws2812_delay_t0l();
    }
}

static inline __attribute__((always_inline)) void ws2812_send_byte(volatile gpio_group_regs_t *regs, uint32_t mask,
    uint8_t data)
{
    for (int i = 7; i >= 0; i--) {
        ws2812_send_bit(regs, mask, (uint8_t)((data >> i) & 0x01U));
    }
}

static errcode_t ws2812_cache_gpio_regs(uint8_t data_pin)
{
    uint32_t channel;
    uint32_t group;
    uint32_t group_pin;
    errcode_t ret = hal_gpio_v150_pin_info_get(data_pin, &channel, &group, &group_pin);

    if (ret != ERRCODE_SUCC) {
        g_gpio_regs = NULL;
        g_gpio_mask = 0;
        return ret;
    }

    g_gpio_regs = &gpios_v150_regs(channel)->gpio_group_cfg[group];
    g_gpio_mask = 1U << group_pin;
    return ERRCODE_SUCC;
}

errcode_t ws2812_init(uint8_t data_pin)
{
    errcode_t ret;

    g_data_pin = data_pin;
    uapi_pin_set_mode(g_data_pin, HAL_PIO_FUNC_GPIO);
    (void)uapi_pin_set_pull(g_data_pin, PIN_PULL_TYPE_DISABLE);
    (void)uapi_pin_set_ds(g_data_pin, PIN_DS_7);
    uapi_gpio_set_dir(g_data_pin, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(g_data_pin, GPIO_LEVEL_LOW);

    ret = ws2812_cache_gpio_regs(g_data_pin);
    if (ret != ERRCODE_SUCC) {
        return ret;
    }

    ws2812_clear_show();
    return ERRCODE_SUCC;
}

void ws2812_set_pixel(uint16_t index, ws2812_color_t color)
{
    if (index >= WS2812_LED_COUNT) {
        return;
    }
    g_pixels[index] = color;
}

void ws2812_fill(ws2812_color_t color)
{
    uint16_t i;

    for (i = 0; i < WS2812_LED_COUNT; i++) {
        g_pixels[i] = color;
    }
}

void ws2812_clear(void)
{
    ws2812_fill(WS2812_COLOR_OFF);
}

void ws2812_clear_show(void)
{
    ws2812_set_brightness(255);
    ws2812_clear();
    for (uint8_t i = 0; i < WS2812_OFF_REPEAT; i++) {
        ws2812_show();
    }
}

void ws2812_set_brightness(uint8_t brightness)
{
    g_brightness = brightness;
}

WS2812_FAST_TEXT void ws2812_show(void)
{
    uint16_t i;
    uint16_t len;
    uint32_t irq_state;
    volatile gpio_group_regs_t *regs = g_gpio_regs;
    uint32_t mask = g_gpio_mask;

    if (regs == NULL || mask == 0U) {
        return;
    }

    ws2812_build_tx_buffer();
    ws2812_gpio_low(regs, mask);
    uapi_tcxo_delay_us(WS2812_RESET_US);

    irq_state = LOS_IntLock();
    len = (uint16_t)(WS2812_LED_COUNT * WS2812_BYTES_PER_PIXEL);
    for (i = 0; i < len; i++) {
        ws2812_send_byte(regs, mask, g_tx_buf[i]);
    }
    ws2812_gpio_low(regs, mask);
    LOS_IntRestore(irq_state);

    uapi_tcxo_delay_us(WS2812_RESET_US);
}
