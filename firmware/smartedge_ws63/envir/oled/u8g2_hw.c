/*
 * Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2023-2023. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "../../csrc/u8x8.h"
#include "i2c.h"
#include "soc_osal.h"
#include "pinctrl.h"

#define CONFIG_I2C_SCL_MASTER_PIN 16
#define CONFIG_I2C_SDA_MASTER_PIN 15
#define CONFIG_I2C_MASTER_PIN_MODE 2
#define I2C_SLAVE_ADDR 0x3C
#define I2C_MASTER_BUS_ID 1
#define I2C_SET_BAUDRATE 100000

static void u8g2_i2c_init(void)
{
    uapi_pin_set_mode(CONFIG_I2C_SCL_MASTER_PIN, CONFIG_I2C_MASTER_PIN_MODE);
    uapi_pin_set_mode(CONFIG_I2C_SDA_MASTER_PIN, CONFIG_I2C_MASTER_PIN_MODE);
    uapi_i2c_master_init(I2C_MASTER_BUS_ID, I2C_SET_BAUDRATE, 0);
}

uint8_t u8g2_gpio_and_delay_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg, void *arg_ptr)
{
    unused(u8x8);
    unused(arg_ptr);
    switch (msg) {
        case U8X8_MSG_DELAY_100NANO:
            break;
        case U8X8_MSG_DELAY_10MICRO:
            break;
        case U8X8_MSG_DELAY_MILLI:
            osal_msleep(arg);
            break;
        case U8X8_MSG_GPIO_RESET:
            break;
        case U8X8_MSG_GPIO_I2C_CLOCK:
            break;
        case U8X8_MSG_GPIO_I2C_DATA:
            break;
        default:
            return 0;
    }
    return 1;
}

uint8_t u8g2_byte_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg, void *arg_ptr)
{
    unused(u8x8);
    static uint8_t buffer[256];
    static uint8_t buf_index = 0;

    switch (msg) {
        case U8X8_MSG_BYTE_SEND:
            for (uint8_t i = 0; i < arg; i++) {
                buffer[buf_index++] = ((uint8_t *)arg_ptr)[i];
            }
            break;
        case U8X8_MSG_BYTE_START_TRANSFER:
            buf_index = 0;
            break;
        case U8X8_MSG_BYTE_END_TRANSFER: {
            i2c_data_t data = {
                .send_buf = buffer,
                .send_len = buf_index,
                .receive_buf = NULL,
                .receive_len = 0
            };
            uapi_i2c_master_write(I2C_MASTER_BUS_ID, I2C_SLAVE_ADDR, &data);
            buf_index = 0;
            break;
        }
        default:
            return 0;
    }
    return 1;
}

void u8g2_hw_init(void)
{
    u8g2_i2c_init();
}
