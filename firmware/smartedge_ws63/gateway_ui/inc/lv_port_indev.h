#ifndef LV_PORT_INDEV_H
#define LV_PORT_INDEV_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

void lv_port_indev_init(void);
lv_indev_t * lv_port_indev_get_indev(void);

#ifdef __cplusplus
}
#endif

#endif