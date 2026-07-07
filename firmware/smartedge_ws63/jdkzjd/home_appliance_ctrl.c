#include "home_appliance_ctrl.h"

#include <string.h>

#include "gpio.h"
#include "hal_gpio.h"
#include "pinctrl.h"
#include "securec.h"
#include "soc_osal.h"

#define HOME_CTRL_TASK_STACK_SIZE      0x1000
#define HOME_CTRL_TASK_PRIO            22
#define HOME_CTRL_DEBOUNCE_MS          20

#ifndef CONFIG_JDKZJD_RELAY1_PIN
#define CONFIG_JDKZJD_RELAY1_PIN 7
#endif
#ifndef CONFIG_JDKZJD_RELAY2_PIN
#define CONFIG_JDKZJD_RELAY2_PIN 6
#endif
#ifndef CONFIG_JDKZJD_RELAY3_PIN
#define CONFIG_JDKZJD_RELAY3_PIN 3
#endif
#ifndef CONFIG_JDKZJD_RELAY4_PIN
#define CONFIG_JDKZJD_RELAY4_PIN 2
#endif

#ifndef CONFIG_JDKZJD_KEY1_PIN
#define CONFIG_JDKZJD_KEY1_PIN 12
#endif
#ifndef CONFIG_JDKZJD_KEY2_PIN
#define CONFIG_JDKZJD_KEY2_PIN 11
#endif
#ifndef CONFIG_JDKZJD_KEY3_PIN
#define CONFIG_JDKZJD_KEY3_PIN 13
#endif
#ifndef CONFIG_JDKZJD_KEY4_PIN
#define CONFIG_JDKZJD_KEY4_PIN 14
#endif

static const pin_t g_relay_pins[HOME_APPLIANCE_RELAY_COUNT] = {
    CONFIG_JDKZJD_RELAY1_PIN,
    CONFIG_JDKZJD_RELAY2_PIN,
    CONFIG_JDKZJD_RELAY3_PIN,
    CONFIG_JDKZJD_RELAY4_PIN
};
static const pin_t g_key_pins[HOME_APPLIANCE_RELAY_COUNT] = {
    CONFIG_JDKZJD_KEY1_PIN,
    CONFIG_JDKZJD_KEY2_PIN,
    CONFIG_JDKZJD_KEY3_PIN,
    CONFIG_JDKZJD_KEY4_PIN
};

static home_appliance_state_t g_state = {0};
static volatile uint8_t g_key_irq_mask = 0;
static volatile bool g_key_scan_pending = false;
static home_appliance_local_change_cb_t g_local_change_cb = NULL;

static pin_mode_t home_ctrl_gpio_mode(pin_t pin)
{
    if (pin == 4) {
        return PIN_MODE_2; /* GPIO4 默认 SSI_CLK，需要切到 GPIO 功能。 */
    }
    if (pin == 5) {
        return PIN_MODE_4; /* GPIO5 默认 SSI_DATA，需要切到 GPIO 功能。 */
    }
    return PIN_MODE_0;
}

static bool home_ctrl_is_key_pressed(pin_t pin)
{
    gpio_level_t level = uapi_gpio_get_val(pin);

#if defined(CONFIG_JDKZJD_KEY_ACTIVE_LEVEL_LOW)
    return (level == GPIO_LEVEL_LOW);
#else
    return (level == GPIO_LEVEL_HIGH);
#endif
}

static void home_ctrl_emit_change(void)
{
    if (g_local_change_cb != NULL) {
        g_local_change_cb(&g_state);
    }
}

static void home_ctrl_apply_relay(uint8_t relay_index, bool on)
{
    if (relay_index >= HOME_APPLIANCE_RELAY_COUNT) {
        return;
    }

    if (on) {
        g_state.relay_mask |= (uint8_t)(1U << relay_index);
        uapi_gpio_set_val(g_relay_pins[relay_index], GPIO_LEVEL_HIGH);
    } else {
        g_state.relay_mask &= (uint8_t)~(1U << relay_index);
        uapi_gpio_set_val(g_relay_pins[relay_index], GPIO_LEVEL_LOW);
    }
    osal_printk("[jdkzjd][relay] R%u gpio%u=%u mask=0x%02X\r\n",
        (unsigned)(relay_index + 1U),
        (unsigned)g_relay_pins[relay_index],
        on ? 1U : 0U,
        g_state.relay_mask);
}

static void home_ctrl_key_isr(pin_t pin, uintptr_t param)
{
    uint8_t index;

    (void)param;

    for (index = 0; index < HOME_APPLIANCE_RELAY_COUNT; index++) {
        if (g_key_pins[index] == pin) {
            g_key_irq_mask |= (uint8_t)(1U << index);
            g_key_scan_pending = true;
            break;
        }
    }
}

static void home_ctrl_init_relays(void)
{
    uint8_t i;

    for (i = 0; i < HOME_APPLIANCE_RELAY_COUNT; i++) {
        uapi_pin_set_mode(g_relay_pins[i], home_ctrl_gpio_mode(g_relay_pins[i]));
        uapi_pin_set_pull(g_relay_pins[i], PIN_PULL_TYPE_DISABLE);
#if defined(CONFIG_GPIO_SELECT_CORE)
        uapi_gpio_select_core(g_relay_pins[i], CORES_APPS_CORE);
#endif
        uapi_gpio_set_dir(g_relay_pins[i], GPIO_DIRECTION_OUTPUT);
        uapi_gpio_set_val(g_relay_pins[i], GPIO_LEVEL_LOW);
        osal_printk("[jdkzjd][relay] init R%u gpio%u mode=%u off\r\n",
            (unsigned)(i + 1U),
            (unsigned)g_relay_pins[i],
            (unsigned)home_ctrl_gpio_mode(g_relay_pins[i]));
    }
}

static void home_ctrl_init_keys(void)
{
    uint8_t i;

    for (i = 0; i < HOME_APPLIANCE_RELAY_COUNT; i++) {
        uapi_pin_set_mode(g_key_pins[i], home_ctrl_gpio_mode(g_key_pins[i]));
        uapi_pin_set_pull(g_key_pins[i], PIN_PULL_TYPE_UP);
#if defined(CONFIG_GPIO_SELECT_CORE)
        uapi_gpio_select_core(g_key_pins[i], CORES_APPS_CORE);
#endif
        uapi_gpio_set_dir(g_key_pins[i], GPIO_DIRECTION_INPUT);
        (void)uapi_gpio_register_isr_func(g_key_pins[i], GPIO_INTERRUPT_FALLING_EDGE, home_ctrl_key_isr);
        osal_printk("[jdkzjd][key] init K%u gpio%u mode=%u active=%s\r\n",
            (unsigned)(i + 1U),
            (unsigned)g_key_pins[i],
            (unsigned)home_ctrl_gpio_mode(g_key_pins[i]),
#if defined(CONFIG_JDKZJD_KEY_ACTIVE_LEVEL_LOW)
            "low");
#else
            "high");
#endif
    }
}

static void *home_ctrl_task(const char *arg)
{
    uint8_t pending_mask;
    uint8_t i;

    (void)arg;

    while (1) {
        if (!g_key_scan_pending) {
            osal_msleep(10);
            continue;
        }

        osal_msleep(HOME_CTRL_DEBOUNCE_MS);
        pending_mask = g_key_irq_mask;
        g_key_irq_mask = 0;
        g_key_scan_pending = false;

        for (i = 0; i < HOME_APPLIANCE_RELAY_COUNT; i++) {
            if ((pending_mask & (1U << i)) == 0) {
                continue;
            }
            if (!home_ctrl_is_key_pressed(g_key_pins[i])) {
                continue;
            }

            g_state.last_local_key = (uint8_t)(i + 1U);
            g_state.key_pressed_mask ^= (uint8_t)(1U << i);
            (void)home_appliance_ctrl_toggle_relay(i);
            while (home_ctrl_is_key_pressed(g_key_pins[i])) {
                osal_msleep(10);
            }
        }
    }

    return NULL;
}

errcode_t home_appliance_ctrl_init(void)
{
    osal_task *task_handle = NULL;

    uapi_pin_init();
    uapi_gpio_init();
    (void)memset_s(&g_state, sizeof(g_state), 0, sizeof(g_state));
    home_ctrl_init_relays();
    home_ctrl_init_keys();

    osal_kthread_lock();
    task_handle = osal_kthread_create((osal_kthread_handler)home_ctrl_task, NULL,
        "HomeCtrlTask", HOME_CTRL_TASK_STACK_SIZE);
    if (task_handle != NULL) {
        (void)osal_kthread_set_priority(task_handle, HOME_CTRL_TASK_PRIO);
    }
    osal_kthread_unlock();

    return (task_handle != NULL) ? ERRCODE_SUCC : ERRCODE_FAIL;
}

errcode_t home_appliance_ctrl_set_relay(uint8_t relay_index, bool on)
{
    if (relay_index >= HOME_APPLIANCE_RELAY_COUNT) {
        return ERRCODE_INVALID_PARAM;
    }

    home_ctrl_apply_relay(relay_index, on);
    home_ctrl_emit_change();
    return ERRCODE_SUCC;
}

errcode_t home_appliance_ctrl_toggle_relay(uint8_t relay_index)
{
    bool on;

    if (relay_index >= HOME_APPLIANCE_RELAY_COUNT) {
        return ERRCODE_INVALID_PARAM;
    }

    on = ((g_state.relay_mask & (1U << relay_index)) == 0);
    home_ctrl_apply_relay(relay_index, on);
    home_ctrl_emit_change();
    return ERRCODE_SUCC;
}

void home_appliance_ctrl_get_state(home_appliance_state_t *state)
{
    if (state == NULL) {
        return;
    }

    (void)memcpy_s(state, sizeof(*state), &g_state, sizeof(g_state));
}

void home_appliance_ctrl_register_local_change_cb(home_appliance_local_change_cb_t callback)
{
    g_local_change_cb = callback;
}
