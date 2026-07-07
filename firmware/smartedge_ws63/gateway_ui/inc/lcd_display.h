#ifndef LCD_DISPLAY_H
#define LCD_DISPLAY_H

#include "lcd_bench_config.h"
#include "stdint.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LCD_WIDTH CONFIG_LCDV427_WIDTH
#define LCD_HEIGHT CONFIG_LCDV427_HEIGHT

#define COLOR_BLACK     0x0000
#define COLOR_WHITE     0xFFFF
#define COLOR_RED       0xF800
#define COLOR_GREEN     0x07E0
#define COLOR_BLUE      0x001F
#define COLOR_YELLOW    0xFFE0
#define COLOR_MAGENTA   0xF81F
#define COLOR_CYAN      0x7FFF
#define COLOR_GRAY      0x8410

void lcd_set_zone(uint16_t x1, uint16_t x2, uint16_t y1, uint16_t y2);
void lcd_draw_start(void);
void lcd_draw_buf(uint8_t *buff, uint32_t buff_len);
void lcd_fill_screen(uint16_t color);
void lcd_draw_pixel(uint16_t x, uint16_t y, uint16_t color);
void lcd_draw_line(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color);
void lcd_draw_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color);
void lcd_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color);
void lcd_draw_circle(uint16_t x, uint16_t y, uint16_t radius, uint16_t color);
void lcd_fill_circle(uint16_t x, uint16_t y, uint16_t radius, uint16_t color);
void lcd_draw_image(uint16_t x, uint16_t y, uint16_t width, uint16_t height, const uint8_t *data);

#ifdef __cplusplus
}
#endif

#endif
