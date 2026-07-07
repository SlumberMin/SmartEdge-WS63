#ifndef TRICOLOR_LED_H
#define TRICOLOR_LED_H

#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TRICOLOR_LED_PIN 5
#define TRICOLOR_LED_MODE 4

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} tricolor_led_color_t;

errcode_t tricolor_led_init(void);
errcode_t tricolor_led_deinit(void);
errcode_t tricolor_led_set_color(uint8_t red, uint8_t green, uint8_t blue);
errcode_t tricolor_led_set_red(uint8_t value);
errcode_t tricolor_led_set_green(uint8_t value);
errcode_t tricolor_led_set_blue(uint8_t value);
errcode_t tricolor_led_turn_off(void);
errcode_t tricolor_led_turn_on(void);
tricolor_led_color_t tricolor_led_get_color(void);
uint8_t tricolor_led_is_on(void);
void tricolor_led_process_pending(void);

#ifdef __cplusplus
}
#endif

#endif
