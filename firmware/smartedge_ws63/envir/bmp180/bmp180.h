/**
 * @file   bmp180.h
 * @brief  BMP180 气压传感器驱动 (I2C)
 *
 * 硬件: SCH_环境监测节点_2026-06-14.pdf
 *   I2C地址: 0x77 (7-bit)
 *   I2C总线: SCL=GPIO16, SDA=GPIO15 (与其他I2C传感器共享)
 */

#ifndef BMP180_H
#define BMP180_H

#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t pressure_pa;     /* 气压 (Pa) */
    int32_t temperature_tenth; /* 温度 (0.1°C) */
    int32_t altitude_cm;     /* 海拔 (cm, 基于标准大气压换算) */
} bmp180_data_t;

errcode_t bmp180_init(uint8_t i2c_bus);
errcode_t bmp180_read(bmp180_data_t *data);

#ifdef __cplusplus
}
#endif

#endif /* BMP180_H */
