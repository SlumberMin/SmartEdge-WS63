#ifndef KEY_DRIVER_H
#define KEY_DRIVER_H

#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KEY_COUNT 3

#ifdef CONFIG_KEY1_PIN
#define KEY_PIN_1 CONFIG_KEY1_PIN
#else
#define KEY_PIN_1 6
#endif

#ifdef CONFIG_KEY2_PIN
#define KEY_PIN_2 CONFIG_KEY2_PIN
#else
#define KEY_PIN_2 4
#endif

#ifdef CONFIG_KEY3_PIN
#define KEY_PIN_3 CONFIG_KEY3_PIN
#else
#define KEY_PIN_3 14
#endif

#define KEY_DEBOUNCE_MS 20
#define KEY_SHORT_PRESS_MS 50
#define KEY_LONG_PRESS_MS 700
#define KEY_VERY_LONG_PRESS_MS 1800

typedef enum {
    KEY_EVENT_SHORT_PRESS = 0,
    KEY_EVENT_LONG_PRESS,
    KEY_EVENT_VERY_LONG_PRESS,
    KEY_EVENT_COMBO_PRESS,
    KEY_EVENT_MAX
} key_event_type_t;

typedef enum {
    KEY_1 = 0,
    KEY_2,
    KEY_3,
    KEY_MAX
} key_id_t;

typedef void (*key_callback_t)(key_id_t key_id, key_event_type_t event_type);

errcode_t key_driver_init(void);
errcode_t key_driver_deinit(void);
errcode_t key_driver_register_callback(key_callback_t callback);
errcode_t key_driver_unregister_callback(void);
void key_driver_task(void);

#ifdef __cplusplus
}
#endif

#endif
