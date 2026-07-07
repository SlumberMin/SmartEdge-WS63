/**
 * @brief  CST816S touch controller driver (I2C)
 *
 * Hardware: SCH_主网关核心板_2026-06-14.pdf
 *   I2C bus: SDA=GPIO_10, SCL=GPIO_12 (shared with PAJ7620U2 gesture sensor)
 *   Touch INT: NOT connected (NC) — use polling mode
 *   Touch RST: NOT connected (NC) — skip hardware reset
 */

#include "pinctrl.h"
#include "i2c.h"
#include "gpio.h"
#include "soc_osal.h"
#include "stdint.h"
#include "common_def.h"
#include "errcode.h"
#include "touch.h"

#define I2C_BAUDRATE 400000
#define I2C_PIN_MODE 2

static void touch_i2c_init_pin(void)
{
    /* GPIO_12 → I2C SCL, GPIO_10 → I2C SDA */
    uapi_pin_set_mode(CONFIG_TOUCH_I2C_SCL_PIN, I2C_PIN_MODE);
    uapi_pin_set_mode(CONFIG_TOUCH_I2C_SDA_PIN, I2C_PIN_MODE);
    uapi_pin_set_pull(CONFIG_TOUCH_I2C_SCL_PIN, PIN_PULL_TYPE_UP);
    uapi_pin_set_pull(CONFIG_TOUCH_I2C_SDA_PIN, PIN_PULL_TYPE_UP);
}

void touch_init(void)
{
    errcode_t ret;

    /*
     * Latest PCB: touch RST pin is NOT connected (NC).
     * Skip hardware reset — CST816S auto-resets on power-up.
     */

    touch_i2c_init_pin();

    ret = uapi_i2c_master_init(CONFIG_TOUCH_I2C_BUS_ID, I2C_BAUDRATE, 0);
    if (ret != ERRCODE_SUCC) {
        osal_printk("Touch I2C init failed! ret=0x%x\r\n", ret);
        return;
    }

    osal_msleep(50);
}

int touch_read_data(touch_data_t *data)
{
    uint8_t buf[16] = {0};
    int ret;
    i2c_data_t i2c_data;
    uint8_t reg_addr = 0x00;

    if (data == NULL) {
        return -1;
    }

    i2c_data.send_buf = &reg_addr;
    i2c_data.send_len = 1;
    i2c_data.receive_buf = buf;
    i2c_data.receive_len = 8;

    ret = uapi_i2c_master_writeread(CONFIG_TOUCH_I2C_BUS_ID, CTP_ADDR, &i2c_data);
    if (ret != ERRCODE_SUCC) {
        return ret;
    }

    data->point_num = buf[2] & 0x0F;

    if (data->point_num > 0) {
        data->points[0].x = ((uint16_t)(buf[3] & 0x0F) << 8) | buf[4];
        data->points[0].y = ((uint16_t)(buf[5] & 0x0F) << 8) | buf[6];
        data->points[0].event = buf[7];
        data->points[0].id = buf[2] >> 4;
        data->points[0].pressure = 0;
    }

    return ERRCODE_SUCC;
}

int touch_get_single_point(uint16_t *x, uint16_t *y)
{
    touch_data_t data;
    int ret;

    if (x == NULL || y == NULL) {
        return -1;
    }

    ret = touch_read_data(&data);
    if (ret != ERRCODE_SUCC) {
        return ret;
    }

    if (data.point_num > 0) {
        *x = data.points[0].x;
        *y = data.points[0].y;
        return ERRCODE_SUCC;
    }

    return -1;
}
