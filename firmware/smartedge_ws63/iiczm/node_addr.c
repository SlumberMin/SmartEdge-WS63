/**
 * @file   node_addr.c
 * @brief  拨码开关节点地址读取
 *
 * 硬件连接 (SCH_智能照明控制节点_2026-06-14.pdf):
 *   GPIO5 → 拨码SW1 Bit0 (低电平=ON)
 *   GPIO6 → 拨码SW1 Bit1 (低电平=ON)
 *   拨码另一端接GND, GPIO内部上拉
 */

#include "node_addr.h"
#include "gpio.h"
#include "pinctrl.h"

static uint8_t g_pin_bit0 = 5;
static uint8_t g_pin_bit1 = 6;

errcode_t node_addr_init(uint8_t pin_bit0, uint8_t pin_bit1)
{
    g_pin_bit0 = pin_bit0;
    g_pin_bit1 = pin_bit1;

    /* 配置为输入, 内部上拉 (拨码接GND, ON=低电平) */
    uapi_pin_set_mode(g_pin_bit0, HAL_PIO_FUNC_GPIO);
    uapi_pin_set_pull(g_pin_bit0, PIN_PULL_TYPE_UP);
    uapi_gpio_set_dir(g_pin_bit0, GPIO_DIRECTION_INPUT);

    uapi_pin_set_mode(g_pin_bit1, HAL_PIO_FUNC_GPIO);
    uapi_pin_set_pull(g_pin_bit1, PIN_PULL_TYPE_UP);
    uapi_gpio_set_dir(g_pin_bit1, GPIO_DIRECTION_INPUT);

    return ERRCODE_SUCC;
}

uint8_t node_addr_read_switch(void)
{
    uint8_t bit0 = (uapi_gpio_get_val(g_pin_bit0) == GPIO_LEVEL_LOW) ? 1 : 0;
    uint8_t bit1 = (uapi_gpio_get_val(g_pin_bit1) == GPIO_LEVEL_LOW) ? 1 : 0;
    return (bit1 << 1) | bit0;
}

uint8_t node_addr_get(uint8_t base_addr)
{
    return base_addr + node_addr_read_switch();
}
