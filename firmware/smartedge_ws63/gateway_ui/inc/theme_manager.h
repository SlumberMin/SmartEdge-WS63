#ifndef THEME_MANAGER_H
#define THEME_MANAGER_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char name[32];
    char wallpaper[64];
    uint32_t bg_top;
    uint32_t bg_bottom;
    uint32_t accent;
    uint32_t glow_a;
    uint32_t glow_b;
    uint32_t panel;
    uint32_t text;
    uint32_t text_dim;
    uint8_t motion;
    bool valid;
} theme_manager_config_t;

errcode_t theme_manager_init(void);
errcode_t theme_manager_load_active(void);
bool theme_manager_is_active_loaded(void);
const theme_manager_config_t *theme_manager_get_active(void);
const char *theme_manager_status_text(void);

#ifdef __cplusplus
}
#endif

#endif
