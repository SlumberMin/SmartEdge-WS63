#include "dht20.h"
#include "i2c.h"
#include "soc_osal.h"

void dht20_init(i2c_bus_t bus)
{
    uint8_t cmd[3] = {DHT20_CMD_INIT, 0x08, 0x00};
    i2c_data_t data = {
        .send_buf = cmd,
        .send_len = 3,
        .receive_buf = NULL,
        .receive_len = 0
    };

    (void)uapi_i2c_master_write(bus, DHT20_I2C_ADDR, &data);
    osal_msleep(100);
}

uint8_t dht20_read_status(i2c_bus_t bus)
{
    uint8_t cmd = 0x71;
    uint8_t status = 0;
    
    i2c_data_t data = {
        .send_buf = &cmd,
        .send_len = 1,
        .receive_buf = &status,
        .receive_len = 1
    };
    
    errcode_t ret = uapi_i2c_master_writeread(bus, DHT20_I2C_ADDR, &data);
    if (ret != 0) {
        return 0xFF;
    }
    
    return status;
}

errcode_t dht20_read_data(i2c_bus_t bus, dht20_data_t *data)
{
    uint8_t cmd[3] = {DHT20_CMD_MEASURE, 0x33, 0x00};
    uint8_t recv_buf[6] = {0};

    i2c_data_t write_data = {
        .send_buf = cmd,
        .send_len = 3,
        .receive_buf = NULL,
        .receive_len = 0
    };

    errcode_t ret = uapi_i2c_master_write(bus, DHT20_I2C_ADDR, &write_data);
    if (ret != 0) {
        return ret;
    }

    osal_msleep(80);

    uint16_t cnt = 0;
    uint8_t status = dht20_read_status(bus);
    while ((status & 0x80) == 0x80) {
        osal_msleep(5);
        status = dht20_read_status(bus);
        if (cnt++ >= 100) {
            return 0xFFFFFFFF;
        }
    }

    uint8_t read_cmd = 0x71;
    i2c_data_t read_data = {
        .send_buf = &read_cmd,
        .send_len = 1,
        .receive_buf = recv_buf,
        .receive_len = 6
    };

    ret = uapi_i2c_master_writeread(bus, DHT20_I2C_ADDR, &read_data);
    if (ret != 0) {
        return ret;
    }

    uint32_t humidity_raw = ((uint32_t)recv_buf[1] << 12) | ((uint32_t)recv_buf[2] << 4) | ((uint32_t)(recv_buf[3] >> 4) & 0x0F);
    uint32_t temp_raw = (((uint32_t)recv_buf[3] & 0x0F) << 16) | ((uint32_t)recv_buf[4] << 8) | recv_buf[5];

    data->humidity_tenths = (uint16_t)(humidity_raw / 1049U);
    data->temperature_tenths = (int16_t)((int32_t)((temp_raw * 1000U) / 524288U) - 500);

    osal_printk("[DHT20] raw H=%u T=%u -> hum_tenths=%u temp_tenths=%d\r\n",
        (unsigned)humidity_raw, (unsigned)temp_raw,
        (unsigned)data->humidity_tenths, (int)data->temperature_tenths);

    return 0;
}
