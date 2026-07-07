/**
 * @file   dc01_pm25.h
 * @brief  DC01 红外PM2.5传感器驱动 (UART)
 *
 * 硬件: SCH_环境监测节点_2026-06-14.pdf
 *   TXD → GPIO8 (MCU接收), RXD → GPIO7 (MCU发送)
 *   波特率: 9600bps, 8N1
 */

#ifndef DC01_PM25_H
#define DC01_PM25_H

#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t pm25_ugm3;   /* PM2.5浓度 (μg/m³) */
    uint16_t pm10_ugm3;   /* reserved: 当前DC01资料只输出PM2.5 */
} dc01_data_t;

/**
 * @brief 初始化DC01 UART
 * @param uart_bus UART总线号
 * @param tx_pin MCU发送引脚 (连接DC01 RXD)
 * @param rx_pin MCU接收引脚 (连接DC01 TXD)
 */
errcode_t dc01_init(uint8_t uart_bus, uint8_t tx_pin, uint8_t rx_pin);

/**
 * @brief 读取PM2.5数据
 * @param data 输出数据
 * @return ERRCODE_SUCC 成功, ERRCODE_FAIL 无数据或校验错误
 */
errcode_t dc01_read(dc01_data_t *data);

#ifdef __cplusplus
}
#endif

#endif /* DC01_PM25_H */
