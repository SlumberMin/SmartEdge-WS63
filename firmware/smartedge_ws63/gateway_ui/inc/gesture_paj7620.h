#ifndef GESTURE_PAJ7620_H
#define GESTURE_PAJ7620_H

#include <stdbool.h>
#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PAJ7620_GESTURE_NONE = 0,
    PAJ7620_GESTURE_UP = 1,
    PAJ7620_GESTURE_DOWN,
    PAJ7620_GESTURE_LEFT,
    PAJ7620_GESTURE_RIGHT,
    PAJ7620_GESTURE_FORWARD,
    PAJ7620_GESTURE_BACKWARD,
    PAJ7620_GESTURE_CLOCKWISE,
    PAJ7620_GESTURE_COUNTER_CLOCKWISE,
    PAJ7620_GESTURE_WAVE,
} paj7620_gesture_t;

errcode_t paj7620_init(void);
errcode_t paj7620_read_gesture(paj7620_gesture_t *gesture);
bool paj7620_is_ready(void);
const char *paj7620_status_text(void);
const char *paj7620_gesture_name(paj7620_gesture_t gesture);

#ifdef __cplusplus
}
#endif

#endif
