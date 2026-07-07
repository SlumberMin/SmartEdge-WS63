#include "bh1750.h"
#include "i2c.h"
#include "soc_osal.h"

void bh1750_init(i2c_bus_t bus)
{
    uint8_t cmd = BH1750_CMD_CONT_H_RES_MODE;
    i2c_data_t data = {
        .send_buf = &cmd,
        .send_len = 1,
        .receive_buf = NULL,
        .receive_len = 0
    };
    
    osal_printk("[BH1750] Init with 7-bit addr 0x%02X\r\n", BH1750_ADDR);
    errcode_t ret = uapi_i2c_master_write(bus, BH1750_ADDR, &data);
    osal_printk("[BH1750] Init write ret: %d\r\n", ret);
    osal_msleep(180);
}

uint16_t bh1750_read_light(i2c_bus_t bus)
{
    uint8_t cmd = BH1750_CMD_CONT_H_RES_MODE;
    uint8_t data_buf[2] = {0xAA, 0xAA};
    i2c_data_t data = {
        .send_buf = &cmd,
        .send_len = 1,
        .receive_buf = data_buf,
        .receive_len = 2
    };

    errcode_t ret = uapi_i2c_master_writeread(bus, BH1750_ADDR, &data);
    osal_printk("[BH1750] WriteRead ret: %d, data[0]: 0x%02X, data[1]: 0x%02X\r\n", ret, data_buf[0], data_buf[1]);

    uint16_t raw_value = (data_buf[0] << 8) | data_buf[1];
    return (uint16_t)((uint32_t)raw_value * 5U / 6U);
}