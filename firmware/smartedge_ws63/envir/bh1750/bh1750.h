#ifndef BH1750_H
#define BH1750_H

#include <stdint.h>
#include "platform_core.h"

#define BH1750_ADDR 0x23

#define BH1750_CMD_POWER_DOWN 0x00
#define BH1750_CMD_POWER_ON 0x01
#define BH1750_CMD_RESET 0x07

#define BH1750_CMD_CONT_H_RES_MODE 0x10
#define BH1750_CMD_CONT_H_RES_MODE2 0x11
#define BH1750_CMD_CONT_L_RES_MODE 0x13
#define BH1750_CMD_ONCE_H_RES_MODE 0x20
#define BH1750_CMD_ONCE_H_RES_MODE2 0x21
#define BH1750_CMD_ONCE_L_RES_MODE 0x23

void bh1750_init(i2c_bus_t bus);
uint16_t bh1750_read_light(i2c_bus_t bus);

#endif