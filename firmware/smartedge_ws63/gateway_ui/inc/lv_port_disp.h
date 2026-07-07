#ifndef LV_PORT_DISP_H
#define LV_PORT_DISP_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

void lv_port_disp_init(void);
lv_display_t * lv_port_disp_get_display(void);

#ifdef __cplusplus
}
#endif

#endif