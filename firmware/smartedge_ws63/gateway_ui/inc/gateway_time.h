#ifndef GATEWAY_TIME_H
#define GATEWAY_TIME_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    uint8_t weekday; /* 0=Sunday */
    bool synced;
} gateway_time_t;

errcode_t gateway_time_init(void);
void gateway_time_process(void);
bool gateway_time_is_synced(void);
bool gateway_time_get_local(gateway_time_t *out_time);
const char *gateway_time_status_text(void);

#ifdef __cplusplus
}
#endif

#endif
