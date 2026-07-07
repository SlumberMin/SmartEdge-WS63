#include "security_ctrl.h"

#include <string.h>

#include "gpio.h"
#include "hal_gpio.h"
#include "pinctrl.h"
#include "soc_osal.h"
#include "tcxo.h"

#ifndef CONFIG_SECURITY_DOOR_PIN
#define CONFIG_SECURITY_DOOR_PIN 2
#endif
#ifndef CONFIG_SECURITY_SMOKE_PIN
#define CONFIG_SECURITY_SMOKE_PIN 10
#endif
#ifndef CONFIG_SECURITY_WATER_PIN
#define CONFIG_SECURITY_WATER_PIN 13
#endif
#ifndef CONFIG_SECURITY_BUTTON_PIN
#define CONFIG_SECURITY_BUTTON_PIN 11
#endif
#ifndef CONFIG_SECURITY_BUZZER_PIN
#define CONFIG_SECURITY_BUZZER_PIN 5
#endif
#ifndef CONFIG_SECURITY_SMOKE_ACTIVE_HIGH
#define CONFIG_SECURITY_SMOKE_ACTIVE_HIGH 1
#endif
#ifndef CONFIG_SECURITY_WATER_ACTIVE_HIGH
#define CONFIG_SECURITY_WATER_ACTIVE_HIGH 0
#endif
#ifndef CONFIG_SECURITY_BUZZER_ACTIVE_HIGH
#define CONFIG_SECURITY_BUZZER_ACTIVE_HIGH 1
#endif
#ifndef CONFIG_SECURITY_DEBOUNCE_COUNT
#define CONFIG_SECURITY_DEBOUNCE_COUNT 3
#endif

#define SECURITY_ALARM_NONE    0x00
#define SECURITY_ALARM_DOOR    0x01
#define SECURITY_ALARM_WATER   0x02
#define SECURITY_ALARM_SMOKE   0x03
#define SECURITY_ALARM_BUTTON  0x05

typedef struct {
    pin_t pin;
    gpio_level_t stable_level;
    gpio_level_t last_raw;
    uint8_t same_count;
} debounced_input_t;

static security_state_t g_state;
static debounced_input_t g_inputs[4];
static bool g_buzzer_on = false;

static pin_mode_t security_gpio_mode(pin_t pin)
{
    if (pin == 4) {
        return 2;
    }
    if (pin == 5) {
        return 4;
    }
    return 0;
}

static bool level_active(gpio_level_t level, bool active_high)
{
    return active_high ? (level == GPIO_LEVEL_HIGH) : (level == GPIO_LEVEL_LOW);
}

static void buzzer_set(bool on)
{
    gpio_level_t active = CONFIG_SECURITY_BUZZER_ACTIVE_HIGH ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW;
    gpio_level_t idle = CONFIG_SECURITY_BUZZER_ACTIVE_HIGH ? GPIO_LEVEL_LOW : GPIO_LEVEL_HIGH;

    if (g_buzzer_on == on) {
        return;
    }
    g_buzzer_on = on;
    (void)uapi_gpio_set_val(CONFIG_SECURITY_BUZZER_PIN, on ? active : idle);
    osal_printk("[security][buzz] %s gpio%u\r\n", on ? "on" : "off", CONFIG_SECURITY_BUZZER_PIN);
}

static void input_init(debounced_input_t *in, pin_t pin, pin_pull_t pull)
{
    if (in == NULL) {
        return;
    }
    in->pin = pin;
    (void)uapi_pin_set_mode(pin, security_gpio_mode(pin));
    (void)uapi_pin_set_pull(pin, pull);
#if defined(CONFIG_GPIO_SELECT_CORE)
    uapi_gpio_select_core(pin, CORES_APPS_CORE);
#endif
    uapi_gpio_set_dir(pin, GPIO_DIRECTION_INPUT);
    in->stable_level = uapi_gpio_get_val(pin);
    in->last_raw = in->stable_level;
    in->same_count = CONFIG_SECURITY_DEBOUNCE_COUNT;
    osal_printk("[security][in] gpio%u mode=%u pull=%u level=%u\r\n",
        pin, (unsigned)security_gpio_mode(pin), pull, in->stable_level);
}

static bool input_poll(debounced_input_t *in)
{
    gpio_level_t raw;

    if (in == NULL) {
        return false;
    }

    raw = uapi_gpio_get_val(in->pin);
    if (raw == in->last_raw) {
        if (in->same_count < CONFIG_SECURITY_DEBOUNCE_COUNT) {
            in->same_count++;
        }
    } else {
        in->last_raw = raw;
        in->same_count = 1;
    }

    if (in->same_count >= CONFIG_SECURITY_DEBOUNCE_COUNT && in->stable_level != raw) {
        in->stable_level = raw;
        return true;
    }
    return false;
}

static void security_update_derived(void)
{
    bool door_alarm = g_state.armed && g_state.door_open;

    g_state.alarm_active = door_alarm || g_state.water_alarm || g_state.smoke_alarm ||
        g_state.button_alarm || g_state.remote_alarm;
    if (g_state.button_alarm) {
        g_state.alarm_type = SECURITY_ALARM_BUTTON;
        g_state.alarm_level = 2;
    } else if (g_state.smoke_alarm) {
        g_state.alarm_type = SECURITY_ALARM_SMOKE;
        g_state.alarm_level = 2;
    } else if (g_state.water_alarm) {
        g_state.alarm_type = SECURITY_ALARM_WATER;
        g_state.alarm_level = 2;
    } else if (door_alarm) {
        g_state.alarm_type = SECURITY_ALARM_DOOR;
        g_state.alarm_level = 1;
    } else {
        g_state.alarm_type = SECURITY_ALARM_NONE;
        g_state.alarm_level = 0;
    }
}

errcode_t security_ctrl_init(void)
{
    (void)memset(&g_state, 0, sizeof(g_state));
    uapi_gpio_init();

    input_init(&g_inputs[0], CONFIG_SECURITY_DOOR_PIN, PIN_PULL_TYPE_UP);
    input_init(&g_inputs[1], CONFIG_SECURITY_SMOKE_PIN, PIN_PULL_TYPE_DISABLE);
    input_init(&g_inputs[2], CONFIG_SECURITY_WATER_PIN, PIN_PULL_TYPE_DISABLE);
    input_init(&g_inputs[3], CONFIG_SECURITY_BUTTON_PIN, PIN_PULL_TYPE_UP);

    (void)uapi_pin_set_mode(CONFIG_SECURITY_BUZZER_PIN, security_gpio_mode(CONFIG_SECURITY_BUZZER_PIN));
    (void)uapi_pin_set_pull(CONFIG_SECURITY_BUZZER_PIN, PIN_PULL_TYPE_DISABLE);
#if defined(CONFIG_GPIO_SELECT_CORE)
    uapi_gpio_select_core(CONFIG_SECURITY_BUZZER_PIN, CORES_APPS_CORE);
#endif
    uapi_gpio_set_dir(CONFIG_SECURITY_BUZZER_PIN, GPIO_DIRECTION_OUTPUT);
    g_buzzer_on = !CONFIG_SECURITY_BUZZER_ACTIVE_HIGH;
    buzzer_set(false);

    g_state.armed = false;
    (void)security_ctrl_poll(NULL);
    osal_printk("[security] init door=%u smoke=%u water=%u button=%u buzzer=%u smoke_active_high=%u water_active_high=%u\r\n",
        CONFIG_SECURITY_DOOR_PIN, CONFIG_SECURITY_SMOKE_PIN, CONFIG_SECURITY_WATER_PIN,
        CONFIG_SECURITY_BUTTON_PIN, CONFIG_SECURITY_BUZZER_PIN,
        CONFIG_SECURITY_SMOKE_ACTIVE_HIGH, CONFIG_SECURITY_WATER_ACTIVE_HIGH);
    return ERRCODE_SUCC;
}

bool security_ctrl_poll(security_state_t *out_state)
{
    bool changed = false;

    for (uint32_t i = 0; i < 4; i++) {
        changed = input_poll(&g_inputs[i]) || changed;
    }

    g_state.door_open = (g_inputs[0].stable_level == GPIO_LEVEL_HIGH);
    g_state.smoke_alarm = level_active(g_inputs[1].stable_level, CONFIG_SECURITY_SMOKE_ACTIVE_HIGH);
    g_state.water_alarm = level_active(g_inputs[2].stable_level, CONFIG_SECURITY_WATER_ACTIVE_HIGH);
    if (g_inputs[3].stable_level == GPIO_LEVEL_LOW) {
        g_state.button_alarm = true;
        changed = true;
    }
    security_update_derived();

    if (changed) {
        osal_printk("[security] state door=%u smoke=%u water=%u button=%u armed=%u alarm=%u type=%u\r\n",
            g_state.door_open, g_state.smoke_alarm, g_state.water_alarm, g_state.button_alarm,
            g_state.armed, g_state.alarm_active, g_state.alarm_type);
    }

    if (out_state != NULL) {
        *out_state = g_state;
    }
    return changed;
}

void security_ctrl_get_state(security_state_t *out_state)
{
    if (out_state != NULL) {
        *out_state = g_state;
    }
}

void security_ctrl_set_armed(bool armed)
{
    if (g_state.armed != armed) {
        g_state.armed = armed;
        security_update_derived();
        osal_printk("[security] armed=%u\r\n", g_state.armed);
    }
}

void security_ctrl_set_remote_alarm(bool enabled)
{
    if (g_state.remote_alarm != enabled) {
        g_state.remote_alarm = enabled;
        security_update_derived();
        osal_printk("[security] remote_alarm=%u\r\n", g_state.remote_alarm);
    }
}

void security_ctrl_clear_button_alarm(void)
{
    if (g_state.button_alarm) {
        g_state.button_alarm = false;
        security_update_derived();
        osal_printk("[security] button alarm cleared\r\n");
    }
}

void security_ctrl_update_buzzer(void)
{
    static uint32_t last_toggle_ms = 0;
    static bool blink_on = false;
    uint32_t now = (uint32_t)uapi_tcxo_get_ms();

    if (!g_state.alarm_active) {
        blink_on = false;
        buzzer_set(false);
        return;
    }

    if ((now - last_toggle_ms) >= 250U) {
        last_toggle_ms = now;
        blink_on = !blink_on;
        buzzer_set(blink_on);
    }
}
