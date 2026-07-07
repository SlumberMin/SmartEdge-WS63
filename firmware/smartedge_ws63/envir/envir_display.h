#ifndef ENVIR_DISPLAY_H
#define ENVIR_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int16_t temperature_tenths;
    uint16_t humidity_tenths;
    uint16_t light_lux;
    uint16_t eco2_ppm;    /* reserved: SGP30 disabled */
    uint16_t tvoc_ppb;    /* reserved: SGP30 disabled */
    uint16_t pm25_ugm3;
    uint16_t pm10_ugm3;   /* reserved: DC01 only reports PM2.5 */
    uint8_t uv_index;
    int32_t pressure_pa;
    bool sle_connected;
    uint8_t node_addr;
    const char *status_text;
} envir_display_state_t;

void envir_display_init(void);
void envir_display_update(const envir_display_state_t *state);
void envir_display_tick(uint32_t elapsed_ms);

#ifdef __cplusplus
}
#endif

#endif
