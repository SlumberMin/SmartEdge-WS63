/**
 * @file   guva_s12sd.h
 * @brief  GUVA-S12SD 紫外线传感器驱动 (ADC)
 *
 * 硬件: SCH_环境监测节点_2026-06-14.pdf
 *   OUT → GPIO12 (ADC模式)
 *   输出电压与UV指数线性关系: UV Index ≈ Vout / 0.1
 */

#ifndef GUVA_S12SD_H
#define GUVA_S12SD_H

#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t adc_raw;        /* ADC原始值 (0~4095) */
    uint16_t voltage_mv;     /* 传感器输出电压 (mV) */
    uint8_t uv_index;        /* UV指数 (0~11+) */
} guva_data_t;

errcode_t guva_init(uint8_t adc_channel);
errcode_t guva_read(guva_data_t *data);

#ifdef __cplusplus
}
#endif

#endif /* GUVA_S12SD_H */
