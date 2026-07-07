/**
 * @file   node_addr.h
 * @brief  拨码开关节点地址读取
 *
 * 硬件: DSHP02TSGER拨码开关, GPIO5/GPIO6接拨码, 另一端接地
 * 低电平=ON(1), 高电平=OFF(0)
 * 2位拨码 → 地址范围 0~3, 偏移后作为节点地址
 */

#ifndef NODE_ADDR_H
#define NODE_ADDR_H

#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化拨码开关GPIO
 * @param pin_bit0 低位拨码引脚 (默认GPIO5)
 * @param pin_bit1 高位拨码引脚 (默认GPIO6)
 * @return ERRCODE_SUCC
 */
errcode_t node_addr_init(uint8_t pin_bit0, uint8_t pin_bit1);

/**
 * @brief 读取拨码开关值 (0~3)
 * @return 拨码值 (低电平=1, 高电平=0)
 */
uint8_t node_addr_read_switch(void);

/**
 * @brief 获取节点地址 (拨码值 + 基地址偏移)
 * @param base_addr 基地址 (默认0x01)
 * @return 节点地址
 */
uint8_t node_addr_get(uint8_t base_addr);

#ifdef __cplusplus
}
#endif

#endif /* NODE_ADDR_H */
