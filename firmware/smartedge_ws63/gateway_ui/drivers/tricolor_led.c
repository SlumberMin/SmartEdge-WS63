#include "tricolor_led.h"

#include "gpio.h"
#include "pinctrl.h"
#include "soc_osal.h"
#include "tcxo.h"

static tricolor_led_color_t g_current_color = {0, 0, 0};
static uint8_t g_is_on = 0;
static uint32_t g_last_update_time = 0;
static uint8_t g_update_pending = 0;

extern errcode_t uapi_tcxo_delay_count(uint16_t ticks_delay);

static void send_one(void)
{
    uapi_reg_setbit(0x44028030, TRICOLOR_LED_PIN);
    uapi_tcxo_delay_count(8);
    uapi_reg_setbit(0x44028034, TRICOLOR_LED_PIN);
    uapi_tcxo_delay_us(2);
}

static void send_zero(void)
{
    uint32_t preg = 0;
    int i;

    uapi_reg_setbit(0x44028030, TRICOLOR_LED_PIN);
    for (i = 0; i < 7; i++) {
        uapi_reg_read32(0x44028030, preg);
    }
    unused(preg);
    uapi_reg_setbit(0x44028034, TRICOLOR_LED_PIN);
    uapi_tcxo_delay_us(2);
}

static void send_byte(uint8_t data)
{
    int i;

    for (i = 7; i >= 0; i--) {
        if (data & (1 << i)) {
            send_one();
        } else {
            send_zero();
        }
    }
}

static void update_led_immediate(void)
{
    if (!g_is_on) {
        send_byte(0);
        send_byte(0);
        send_byte(0);
        uapi_reg_setbit(0x44028034, TRICOLOR_LED_PIN);
        uapi_tcxo_delay_us(1000);
        return;
    }

    send_byte(g_current_color.green);
    send_byte(g_current_color.red);
    send_byte(g_current_color.blue);
    uapi_reg_setbit(0x44028034, TRICOLOR_LED_PIN);
    uapi_tcxo_delay_us(300);
}

void tricolor_led_process_pending(void)
{
    if (g_update_pending && g_is_on) {
        uint32_t current_time = osal_jiffies_to_msecs(osal_get_jiffies());
        if ((current_time - g_last_update_time) >= 20) {
            update_led_immediate();
            g_update_pending = 0;
            g_last_update_time = current_time;
        }
    }
}

errcode_t tricolor_led_init(void)
{
    uapi_pin_set_mode(TRICOLOR_LED_PIN, TRICOLOR_LED_MODE);
    uapi_gpio_set_dir(TRICOLOR_LED_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_reg_setbit(0x44028034, TRICOLOR_LED_PIN);
    uapi_tcxo_delay_us(1000);

    g_is_on = 0;
    g_current_color.red = 0;
    g_current_color.green = 0;
    g_current_color.blue = 0;
    g_last_update_time = 0;
    g_update_pending = 0;

    send_byte(0);
    send_byte(0);
    send_byte(0);
    uapi_reg_setbit(0x44028034, TRICOLOR_LED_PIN);
    uapi_tcxo_delay_us(1000);
    return ERRCODE_SUCC;
}

errcode_t tricolor_led_deinit(void)
{
    g_is_on = 0;
    g_update_pending = 0;
    update_led_immediate();
    return ERRCODE_SUCC;
}

errcode_t tricolor_led_set_color(uint8_t red, uint8_t green, uint8_t blue)
{
    g_current_color.red = red;
    g_current_color.green = green;
    g_current_color.blue = blue;
    if (g_is_on) {
        g_update_pending = 1;
    }
    return ERRCODE_SUCC;
}

errcode_t tricolor_led_set_red(uint8_t value)
{
    g_current_color.red = value;
    if (g_is_on) {
        g_update_pending = 1;
    }
    return ERRCODE_SUCC;
}

errcode_t tricolor_led_set_green(uint8_t value)
{
    g_current_color.green = value;
    if (g_is_on) {
        g_update_pending = 1;
    }
    return ERRCODE_SUCC;
}

errcode_t tricolor_led_set_blue(uint8_t value)
{
    g_current_color.blue = value;
    if (g_is_on) {
        g_update_pending = 1;
    }
    return ERRCODE_SUCC;
}

errcode_t tricolor_led_turn_off(void)
{
    g_is_on = 0;
    g_update_pending = 0;
    update_led_immediate();
    return ERRCODE_SUCC;
}

errcode_t tricolor_led_turn_on(void)
{
    g_is_on = 1;
    g_update_pending = 0;
    update_led_immediate();
    return ERRCODE_SUCC;
}

tricolor_led_color_t tricolor_led_get_color(void)
{
    return g_current_color;
}

uint8_t tricolor_led_is_on(void)
{
    return g_is_on;
}
