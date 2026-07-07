#ifndef GATEWAY_LATENCY_H
#define GATEWAY_LATENCY_H

#include <stdint.h>
#include "soc_osal.h"

#ifndef CONFIG_GATEWAY_LATENCY_LOG_ENABLE
#define CONFIG_GATEWAY_LATENCY_LOG_ENABLE 1
#endif

static inline uint32_t gateway_latency_now_ms(void)
{
    return osal_jiffies_to_msecs(osal_get_jiffies());
}

static inline void gateway_latency_trace(const char *source, const char *action,
    uint32_t start_ms, const char *result)
{
#if CONFIG_GATEWAY_LATENCY_LOG_ENABLE
    uint32_t end_ms = gateway_latency_now_ms();
    osal_printk("[latency] source=%s action=%s start=%lu end=%lu cost=%lu result=%s\r\n",
        source != NULL ? source : "-",
        action != NULL ? action : "-",
        (unsigned long)start_ms,
        (unsigned long)end_ms,
        (unsigned long)(end_ms - start_ms),
        result != NULL ? result : "-");
#else
    (void)source;
    (void)action;
    (void)start_ms;
    (void)result;
#endif
}

#endif
