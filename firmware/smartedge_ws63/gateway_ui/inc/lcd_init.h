#ifndef LCD_INIT_H
#define LCD_INIT_H

#include "stdint.h"
#include "spi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LCD_CMD_BEGIN_FLAG 0x12345678
#define LCD_CMD_END_FLAG 0x87654321
#define LCD_CMD_DELAY_FLAG 0xff5aa5ff

#define LCDV427_BEGIN_ ((LCD_CMD_BEGIN_FLAG >> 24) & 0xff), ((LCD_CMD_BEGIN_FLAG >> 16) & 0xff), \
                        ((LCD_CMD_BEGIN_FLAG >> 8) & 0xff), (LCD_CMD_BEGIN_FLAG & 0xff)
#define LCDV427_END_   ((LCD_CMD_END_FLAG >> 24) & 0xff), ((LCD_CMD_END_FLAG >> 16) & 0xff), \
                        ((LCD_CMD_END_FLAG >> 8) & 0xff), (LCD_CMD_END_FLAG & 0xff)
#define LCDV427_REGFLAG_DELAY                                                                         \
    ((LCD_CMD_DELAY_FLAG >> 24) & 0xff), ((LCD_CMD_DELAY_FLAG >> 16) & 0xff),       \
        ((LCD_CMD_DELAY_FLAG >> 8) & 0xff), (LCD_CMD_DELAY_FLAG & 0xff)

typedef enum {
    LCD_DIR_NORMAL = 0,
    LCD_DIR_ROTATE_90,
    LCD_DIR_ROTATE_180,
    LCD_DIR_ROTATE_270,
    LCD_DIR_MIRROR,
    LCD_DIR_MIRROR_ROTATE_90,
} lcd_direction_t;

extern const uint8_t LCD_SPI_WS63_CMDLIST[];
extern const uint16_t LCD_SPI_WS63_CMDLIST_LENGTH;

extern spi_xfer_data_t lcd_spi_data;

void lcd_init(void);
void lcd_backlight_set_brightness(uint8_t percent);
uint8_t lcd_backlight_get_brightness(void);
void lcd_set_direction(lcd_direction_t dir);
void lcd_power_on(void);
void lcd_power_off(void);
void lcd_cmd_mode(void);
void lcd_data_mode(void);
void lcd_cs_low(void);
void lcd_cs_high(void);

#ifdef __cplusplus
}
#endif

#endif
