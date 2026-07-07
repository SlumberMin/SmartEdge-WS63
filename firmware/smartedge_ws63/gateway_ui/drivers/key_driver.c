#include "key_driver.h"

#include "gpio.h"
#include "pinctrl.h"
#include "soc_osal.h"

typedef struct {
    key_id_t id;
    pin_t pin;
    uint8_t state;
    uint8_t debounce_state;
    uint32_t debounce_time;
    uint32_t press_time;
    uint8_t event_sent;
    uint8_t long_sent;
} key_state_t;

static key_state_t g_keys[KEY_COUNT] = {
    {KEY_1, KEY_PIN_1, 1, 1, 0, 0, 0, 0},
    {KEY_2, KEY_PIN_2, 1, 1, 0, 0, 0, 0},
    {KEY_3, KEY_PIN_3, 1, 1, 0, 0, 0, 0}
};

static key_callback_t g_callback = NULL;
static uint32_t g_last_scan_time = 0;
static uint8_t g_in_combo = 0;

static pin_mode_t key_pin_mode(pin_t pin)
{
    return (pin == 4) ? PIN_MODE_2 : HAL_PIO_FUNC_GPIO;
}

static void process_single_key_event(key_id_t key_id, key_event_type_t event_type)
{
    if (g_callback != NULL) {
        g_callback(key_id, event_type);
    }
}

errcode_t key_driver_init(void)
{
    int i;

    for (i = 0; i < KEY_COUNT; i++) {
        uapi_pin_set_mode(g_keys[i].pin, key_pin_mode(g_keys[i].pin));
        uapi_pin_set_pull(g_keys[i].pin, PIN_PULL_TYPE_UP);
        uapi_gpio_set_dir(g_keys[i].pin, GPIO_DIRECTION_INPUT);
        osal_msleep(5);
        g_keys[i].state = uapi_gpio_get_val(g_keys[i].pin);
        g_keys[i].debounce_state = g_keys[i].state;
    }

    g_callback = NULL;
    g_last_scan_time = osal_jiffies_to_msecs(osal_get_jiffies());
    g_in_combo = 0;
    return ERRCODE_SUCC;
}

errcode_t key_driver_deinit(void)
{
    g_callback = NULL;
    return ERRCODE_SUCC;
}

errcode_t key_driver_register_callback(key_callback_t callback)
{
    g_callback = callback;
    return ERRCODE_SUCC;
}

errcode_t key_driver_unregister_callback(void)
{
    g_callback = NULL;
    return ERRCODE_SUCC;
}

void key_driver_task(void)
{
    static uint32_t last_combo_time = 0;
    uint32_t current_time = osal_jiffies_to_msecs(osal_get_jiffies());
    uint8_t pressed_count = 0;
    int i;

    if ((current_time - g_last_scan_time) < 10) {
        return;
    }
    g_last_scan_time = current_time;

    for (i = 0; i < KEY_COUNT; i++) {
        uint8_t raw_state = uapi_gpio_get_val(g_keys[i].pin);

        if (raw_state != g_keys[i].debounce_state) {
            g_keys[i].debounce_time = current_time;
            g_keys[i].debounce_state = raw_state;
        }

        if ((current_time - g_keys[i].debounce_time) >= KEY_DEBOUNCE_MS) {
            uint8_t prev_state = g_keys[i].state;
            g_keys[i].state = g_keys[i].debounce_state;

            if (g_keys[i].state != prev_state) {
                if (g_keys[i].state == 0) {
                    g_keys[i].press_time = current_time;
                    g_keys[i].event_sent = 0;
                    g_keys[i].long_sent = 0;
                } else {
                    if (!g_keys[i].event_sent && !g_in_combo) {
                        uint32_t elapsed = current_time - g_keys[i].press_time;
                        if (elapsed >= KEY_SHORT_PRESS_MS && elapsed < KEY_LONG_PRESS_MS) {
                            process_single_key_event(g_keys[i].id, KEY_EVENT_SHORT_PRESS);
                        }
                        g_keys[i].event_sent = 1;
                    }
                    g_keys[i].long_sent = 0;
                }
            }

            if (g_keys[i].state == 0) {
                uint32_t elapsed = current_time - g_keys[i].press_time;

                if (!g_keys[i].long_sent && elapsed >= KEY_VERY_LONG_PRESS_MS) {
                    process_single_key_event(g_keys[i].id, KEY_EVENT_VERY_LONG_PRESS);
                    g_keys[i].long_sent = 1;
                    g_keys[i].event_sent = 1;
                } else if (!g_keys[i].long_sent && elapsed >= KEY_LONG_PRESS_MS) {
                    process_single_key_event(g_keys[i].id, KEY_EVENT_LONG_PRESS);
                    g_keys[i].long_sent = 1;
                }
            }
        }

        if (g_keys[i].state == 0) {
            pressed_count++;
        }
    }

    if (pressed_count >= 2) {
        if (!g_in_combo && (current_time - last_combo_time) > 400) {
            process_single_key_event(KEY_1, KEY_EVENT_COMBO_PRESS);
            g_in_combo = 1;
            last_combo_time = current_time;
        }
    } else {
        if (g_in_combo) {
            for (i = 0; i < KEY_COUNT; i++) {
                g_keys[i].event_sent = 1;
            }
        }
        g_in_combo = 0;
    }
}
