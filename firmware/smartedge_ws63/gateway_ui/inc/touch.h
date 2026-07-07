#ifndef TOUCH_H
#define TOUCH_H

#include "lcd_bench_config.h"
#include "stdint.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CTP_ADDR (CONFIG_TOUCH_ADDR)

#define CST816S_REG_STATUS     0x00
#define CST816S_REG_NUMTOUCH   0x02
#define CST816S_REG_TOUCH1_XH  0x03
#define CST816S_REG_TOUCH1_XL  0x04
#define CST816S_REG_TOUCH1_YH  0x05
#define CST816S_REG_TOUCH1_YL  0x06
#define CST816S_REG_TOUCH1_EVENT 0x07
#define CST816S_REG_TOUCH1_ID  0x08

#define CST816S_REG_TOUCH2_XH  0x09
#define CST816S_REG_TOUCH2_XL  0x0A
#define CST816S_REG_TOUCH2_YH  0x0B
#define CST816S_REG_TOUCH2_YL  0x0C
#define CST816S_REG_TOUCH2_EVENT 0x0D
#define CST816S_REG_TOUCH2_ID  0x0E

#define CST816S_REG_SLEEP      0xA5
#define CST816S_REG_FIRMWARE   0xA6
#define CST816S_REG_CHIPID     0xA7
#define CST816S_REG_AUTO_SLEEP 0xAF

typedef struct {
    uint16_t x;
    uint16_t y;
    uint8_t  pressure;
    uint8_t  id;
    uint8_t  event;
} touch_point_t;

typedef struct {
    uint8_t point_num;
    touch_point_t points[2];
} touch_data_t;

void touch_init(void);
int touch_read_data(touch_data_t *data);
int touch_get_single_point(uint16_t *x, uint16_t *y);

#ifdef __cplusplus
}
#endif

#endif
