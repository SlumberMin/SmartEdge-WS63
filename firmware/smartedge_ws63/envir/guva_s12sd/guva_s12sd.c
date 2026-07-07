/**
 * @file guva_s12sd.c
 * @brief GUVA-S12SD UV sensor driver.
 */

#include "guva_s12sd.h"
#include "adc.h"
#include "adc_porting.h"
#include "soc_osal.h"
#include <stddef.h>

#define GUVA_SAMPLE_COUNT    64
#define GUVA_SAMPLE_DELAY_MS 2

static uint8_t g_channel = 5;

static uint8_t guva_voltage_to_uv_index(uint16_t voltage_mv)
{
    if (voltage_mv < 50) {
        return 0;
    } else if (voltage_mv < 227) {
        return 1;
    } else if (voltage_mv < 318) {
        return 2;
    } else if (voltage_mv < 408) {
        return 3;
    } else if (voltage_mv < 503) {
        return 4;
    } else if (voltage_mv < 606) {
        return 5;
    } else if (voltage_mv < 696) {
        return 6;
    } else if (voltage_mv < 795) {
        return 7;
    } else if (voltage_mv < 881) {
        return 8;
    } else if (voltage_mv < 976) {
        return 9;
    } else if (voltage_mv < 1079) {
        return 10;
    }
    return 11;
}

errcode_t guva_init(uint8_t adc_channel)
{
    errcode_t ret;

    g_channel = adc_channel;
    ret = uapi_adc_init(ADC_CLOCK_NONE);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[GUVA] adc init failed ret=0x%08X\r\n", (unsigned int)ret);
        return ret;
    }

    ret = uapi_adc_open_channel(g_channel);
    osal_printk("[GUVA] init channel=%u open_ret=0x%08X samples=%u delay=%ums\r\n",
        (unsigned int)g_channel, (unsigned int)ret,
        (unsigned int)GUVA_SAMPLE_COUNT, (unsigned int)GUVA_SAMPLE_DELAY_MS);
    return ret;
}

errcode_t guva_read(guva_data_t *data)
{
    uint32_t sum_mv = 0;
    uint16_t voltage_mv = 0;
    errcode_t ret;

    if (data == NULL) {
        return ERRCODE_FAIL;
    }

    for (uint32_t i = 0; i < GUVA_SAMPLE_COUNT; i++) {
        ret = adc_port_read(g_channel, &voltage_mv);
        if (ret != ERRCODE_SUCC) {
            osal_printk("[GUVA] read failed channel=%u ret=0x%08X sample=%u\r\n",
                (unsigned int)g_channel, (unsigned int)ret, (unsigned int)i);
            return ret;
        }

        sum_mv += voltage_mv;
        if (i + 1 < GUVA_SAMPLE_COUNT) {
            osal_msleep(GUVA_SAMPLE_DELAY_MS);
        }
    }

    data->voltage_mv = (uint16_t)(sum_mv / GUVA_SAMPLE_COUNT);
    data->adc_raw = data->voltage_mv;
    data->uv_index = guva_voltage_to_uv_index(data->voltage_mv);
    osal_printk("[GUVA] channel=%u avg_mv=%u uv=%u\r\n",
        (unsigned int)g_channel, (unsigned int)data->voltage_mv, (unsigned int)data->uv_index);
    return ERRCODE_SUCC;
}
