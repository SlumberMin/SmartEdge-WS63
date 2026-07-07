#ifndef DHT20_H
#define DHT20_H

#include <stdint.h>
#include "errcode.h"
#include "platform_core.h"

#define DHT20_I2C_ADDR 0x38

#define DHT20_CMD_INIT 0xBE
#define DHT20_CMD_MEASURE 0xAC

typedef struct {
    int16_t temperature_tenths;  /* temperature in 0.1 C units */
    uint16_t humidity_tenths;    /* humidity in 0.1 % units */
} dht20_data_t;

void dht20_init(i2c_bus_t bus);
uint8_t dht20_read_status(i2c_bus_t bus);
errcode_t dht20_read_data(i2c_bus_t bus, dht20_data_t *data);

#endif