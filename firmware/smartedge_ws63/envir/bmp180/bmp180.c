/**
 * @file   bmp180.c
 * @brief  BMP180 气压传感器驱动
 *
 * I2C地址: 0x77
 * 寄存器: 温度 0x2E(转换)→0xF6(读), 气压 0x34(转换)→0xF6(读)
 * OSS=0 (单次采样, ~4.5ms)
 */

#include "bmp180.h"
#include "i2c.h"
#include "soc_osal.h"

#define BMP180_ADDR         0x77
#define BMP180_REG_CHIP_ID  0xD0
#define BMP180_CHIP_ID      0x55
#define BMP180_REG_CTRL     0xF4
#define BMP180_REG_DATA     0xF6
#define BMP180_CMD_TEMP     0x2E
#define BMP180_CMD_PRESS    0x34
#define BMP180_OSS          0

static uint8_t g_bus = 1;

/* 校准系数 */
static int16_t ac1, ac2, ac3;
static uint16_t ac4, ac5, ac6;
static int16_t b1, b2, mb, mc, md;

static errcode_t bmp180_write_reg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    i2c_data_t data = {buf, 2, NULL, 0};
    return uapi_i2c_master_write(g_bus, BMP180_ADDR, &data);
}

static errcode_t bmp180_read_regs(uint8_t reg, uint8_t *out, uint8_t len)
{
    i2c_data_t data = {&reg, 1, out, len};
    return uapi_i2c_master_writeread(g_bus, BMP180_ADDR, &data);
}

static int16_t bmp180_read_s16(uint8_t reg)
{
    uint8_t buf[2];
    if (bmp180_read_regs(reg, buf, 2) != ERRCODE_SUCC) return 0;
    return (int16_t)((buf[0] << 8) | buf[1]);
}

static uint16_t bmp180_read_u16(uint8_t reg)
{
    uint8_t buf[2];
    if (bmp180_read_regs(reg, buf, 2) != ERRCODE_SUCC) return 0;
    return (uint16_t)((buf[0] << 8) | buf[1]);
}

static errcode_t bmp180_read_calibration(void)
{
    ac1 = bmp180_read_s16(0xAA);
    ac2 = bmp180_read_s16(0xAC);
    ac3 = bmp180_read_s16(0xAE);
    ac4 = bmp180_read_u16(0xB0);
    ac5 = bmp180_read_u16(0xB2);
    ac6 = bmp180_read_u16(0xB4);
    b1  = bmp180_read_s16(0xB6);
    b2  = bmp180_read_s16(0xB8);
    mb  = bmp180_read_s16(0xBA);
    mc  = bmp180_read_s16(0xBC);
    md  = bmp180_read_s16(0xBE);
    return ERRCODE_SUCC;
}

static int32_t bmp180_read_raw_temp(void)
{
    bmp180_write_reg(BMP180_REG_CTRL, BMP180_CMD_TEMP);
    osal_msleep(5);
    return (int32_t)bmp180_read_u16(BMP180_REG_DATA);
}

static int32_t bmp180_read_raw_press(void)
{
    uint8_t buf[3];
    int32_t raw;

    bmp180_write_reg(BMP180_REG_CTRL, BMP180_CMD_PRESS + (BMP180_OSS << 6));
    osal_msleep(5);
    if (bmp180_read_regs(BMP180_REG_DATA, buf, sizeof(buf)) != ERRCODE_SUCC) {
        return 0;
    }

    raw = ((int32_t)buf[0] << 16) | ((int32_t)buf[1] << 8) | (int32_t)buf[2];
    return raw >> (8 - BMP180_OSS);
}

errcode_t bmp180_init(uint8_t i2c_bus)
{
    uint8_t chip_id = 0;
    g_bus = i2c_bus;

    if (bmp180_read_regs(BMP180_REG_CHIP_ID, &chip_id, 1) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }
    if (chip_id != BMP180_CHIP_ID) {
        return ERRCODE_FAIL;
    }
    return bmp180_read_calibration();
}

errcode_t bmp180_read(bmp180_data_t *data)
{
    if (data == NULL) return ERRCODE_FAIL;

    /* 温度 */
    int32_t ut = bmp180_read_raw_temp();
    int32_t x1 = ((ut - (int32_t)ac6) * (int32_t)ac5) >> 15;
    int32_t x2 = ((int32_t)mc << 11) / (x1 + md);
    int32_t b5 = x1 + x2;
    data->temperature_tenth = (b5 + 8) >> 4;

    /* 气压 */
    int32_t up = bmp180_read_raw_press();
    int32_t b6 = b5 - 4000;
    x1 = ((int32_t)b2 * ((b6 * b6) >> 12)) >> 11;
    x2 = ((int32_t)ac2 * b6) >> 11;
    int32_t x3 = x1 + x2;
    int32_t b3 = ((((int32_t)ac1 * 4 + x3) << BMP180_OSS) + 2) / 4;
    x1 = ((int32_t)ac3 * b6) >> 13;
    x2 = ((int32_t)b1 * ((b6 * b6) >> 12)) >> 16;
    x3 = ((x1 + x2) + 2) >> 2;
    uint32_t b4 = ((uint32_t)ac4 * (uint32_t)(x3 + 32768)) >> 15;
    uint32_t b7 = ((uint32_t)up - (uint32_t)b3) * (50000 >> BMP180_OSS);
    if (b7 < 0x80000000) {
        data->pressure_pa = (int32_t)((b7 * 2) / b4);
    } else {
        data->pressure_pa = (int32_t)((b7 / b4) * 2);
    }
    x1 = (data->pressure_pa >> 8) * (data->pressure_pa >> 8);
    x1 = (x1 * 3038) >> 16;
    x2 = (-7357 * data->pressure_pa) >> 16;
    data->pressure_pa = data->pressure_pa + ((x1 + x2 + 3791) >> 4);
    if (data->pressure_pa < 30000 || data->pressure_pa > 110000) {
        osal_printk("[BMP180] invalid pressure=%ldPa ut=%ld up=%ld\r\n",
            (long)data->pressure_pa, (long)ut, (long)up);
        return ERRCODE_FAIL;
    }

    /* 海拔估算: h = 44330 * (1 - (P/P0)^0.1903), P0=101325Pa */
    data->altitude_cm = (int32_t)(4433000LL * (101325 - data->pressure_pa) / 101325);

    return ERRCODE_SUCC;
}
