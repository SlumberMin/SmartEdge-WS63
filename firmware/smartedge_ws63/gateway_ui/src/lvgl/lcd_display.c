#include "pinctrl.h"
#include "spi.h"
#include "gpio.h"
#include "soc_osal.h"
#include "stdbool.h"
#include "stdint.h"
#include "string.h"
#include "lcd_display.h"
#include "lcd_init.h"

#ifndef CONFIG_LCD_SPI_DMA_EXPERIMENTAL
#define CONFIG_LCD_SPI_DMA_EXPERIMENTAL 0
#endif

#ifndef CONFIG_LCD_SPI_DMA_THRESHOLD
#define CONFIG_LCD_SPI_DMA_THRESHOLD 512
#endif

void lcd_set_zone(uint16_t x1, uint16_t x2, uint16_t y1, uint16_t y2)
{
    uint16_t xpo_s1 = x1;
    uint16_t xpo_s2 = x2;
    uint16_t ypo_s1 = y1;
    uint16_t ypo_s2 = y2;

    uint8_t lcd_area_cmds[2][4] = {
        {(xpo_s1 >> 8), (xpo_s1 & 0xFF), (xpo_s2 >> 8), (xpo_s2 & 0xFF)},
        {(ypo_s1 >> 8), (ypo_s1 & 0xFF), (ypo_s2 >> 8), (ypo_s2 & 0xFF)},
    };

    uint8_t cmd = 0x2A;
    lcd_cmd_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &cmd;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();

    lcd_data_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = lcd_area_cmds[0];
    lcd_spi_data.tx_bytes = 4;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();

    cmd = 0x2B;
    lcd_cmd_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &cmd;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();

    lcd_data_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = lcd_area_cmds[1];
    lcd_spi_data.tx_bytes = 4;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();
}

void lcd_draw_start(void)
{
    uint8_t cmd = 0x2C;
    lcd_cmd_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &cmd;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();
    lcd_data_mode();
}

void lcd_draw_buf(uint8_t *buff, uint32_t buff_len)
{
    const uint32_t chunk_size = 4096;
    uint32_t remaining = buff_len;
    uint32_t offset = 0;

    lcd_cs_low();
    while (remaining > 0) {
        uint32_t chunk = (remaining > chunk_size) ? chunk_size : remaining;
#if CONFIG_LCD_SPI_DMA_EXPERIMENTAL && defined(CONFIG_SPI_SUPPORT_DMA) && (CONFIG_SPI_SUPPORT_DMA == 1) && \
    (!defined(CONFIG_SPI_SUPPORT_POLL_AND_DMA_AUTO_SWITCH) || (CONFIG_SPI_SUPPORT_POLL_AND_DMA_AUTO_SWITCH == 0))
        bool use_dma = (chunk >= CONFIG_LCD_SPI_DMA_THRESHOLD);
        if (use_dma) {
            (void)uapi_spi_set_dma_mode(CONFIG_LCD_SPI_BUS_ID, true, NULL);
        }
#endif
        lcd_spi_data.tx_buff = buff + offset;
        lcd_spi_data.tx_bytes = chunk;
        uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
#if CONFIG_LCD_SPI_DMA_EXPERIMENTAL && defined(CONFIG_SPI_SUPPORT_DMA) && (CONFIG_SPI_SUPPORT_DMA == 1) && \
    (!defined(CONFIG_SPI_SUPPORT_POLL_AND_DMA_AUTO_SWITCH) || (CONFIG_SPI_SUPPORT_POLL_AND_DMA_AUTO_SWITCH == 0))
        if (use_dma) {
            (void)uapi_spi_set_dma_mode(CONFIG_LCD_SPI_BUS_ID, false, NULL);
        }
#endif
        remaining -= chunk;
        offset += chunk;
    }
    lcd_cs_high();
}

void lcd_fill_screen(uint16_t color)
{
    uint8_t line_buff[LCD_WIDTH * 2];
    uint32_t i, j;

    for (i = 0; i < LCD_WIDTH; i++) {
        line_buff[i * 2] = (uint8_t)(color >> 8);
        line_buff[i * 2 + 1] = (uint8_t)(color & 0xFF);
    }

    lcd_set_zone(0, LCD_WIDTH - 1, 0, LCD_HEIGHT - 1);
    lcd_draw_start();

    for (j = 0; j < LCD_HEIGHT; j++) {
        lcd_draw_buf(line_buff, sizeof(line_buff));
    }
}

void lcd_draw_pixel(uint16_t x, uint16_t y, uint16_t color)
{
    if (x >= LCD_WIDTH || y >= LCD_HEIGHT) {
        return;
    }

    lcd_set_zone(x, x, y, y);
    lcd_draw_start();

    uint8_t data[2] = {(color >> 8), (color & 0xFF)};
    lcd_draw_buf(data, 2);
}

void lcd_draw_line(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color)
{
    int32_t dx = (x2 > x1) ? (x2 - x1) : (x1 - x2);
    int32_t dy = (y2 > y1) ? (y2 - y1) : (y1 - y2);
    int32_t sx = (x1 < x2) ? 1 : -1;
    int32_t sy = (y1 < y2) ? 1 : -1;
    int32_t err = dx - dy;
    int32_t e2;

    while (1) {
        lcd_draw_pixel(x1, y1, color);

        if ((x1 == x2) && (y1 == y2)) {
            break;
        }

        e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x1 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y1 += sy;
        }
    }
}

void lcd_draw_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color)
{
    if (x >= LCD_WIDTH || y >= LCD_HEIGHT) {
        return;
    }

    uint16_t x2 = (x + width - 1) < LCD_WIDTH ? (x + width - 1) : (LCD_WIDTH - 1);
    uint16_t y2 = (y + height - 1) < LCD_HEIGHT ? (y + height - 1) : (LCD_HEIGHT - 1);

    lcd_draw_line(x, y, x2, y, color);
    lcd_draw_line(x, y, x, y2, color);
    lcd_draw_line(x2, y, x2, y2, color);
    lcd_draw_line(x, y2, x2, y2, color);
}

void lcd_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint16_t color)
{
    if (x >= LCD_WIDTH || y >= LCD_HEIGHT) {
        return;
    }

    uint16_t x2 = (x + width - 1) < LCD_WIDTH ? (x + width - 1) : (LCD_WIDTH - 1);
    uint16_t y2 = (y + height - 1) < LCD_HEIGHT ? (y + height - 1) : (LCD_HEIGHT - 1);

    uint16_t buff_width = x2 - x + 1;
    uint8_t line_buff[LCD_WIDTH * 2];
    uint32_t i;

    for (i = 0; i < buff_width; i++) {
        line_buff[i * 2] = (uint8_t)(color & 0xFF);
        line_buff[i * 2 + 1] = (uint8_t)(color >> 8);
    }

    lcd_set_zone(x, x2, y, y2);
    lcd_draw_start();

    uint32_t data_len = buff_width * 2;

    for (i = y; i <= y2; i++) {
        lcd_draw_buf(line_buff, data_len);
    }
}

void lcd_draw_circle(uint16_t x, uint16_t y, uint16_t radius, uint16_t color)
{
    int32_t a = 0, b = radius;
    int32_t d = 3 - 2 * radius;

    while (a <= b) {
        lcd_draw_pixel(x + a, y + b, color);
        lcd_draw_pixel(x + b, y + a, color);
        lcd_draw_pixel(x - a, y + b, color);
        lcd_draw_pixel(x - b, y + a, color);
        lcd_draw_pixel(x + a, y - b, color);
        lcd_draw_pixel(x + b, y - a, color);
        lcd_draw_pixel(x - a, y - b, color);
        lcd_draw_pixel(x - b, y - a, color);

        if (d < 0) {
            d = d + 4 * a + 6;
        } else {
            d = d + 4 * (a - b) + 10;
            b--;
        }
        a++;
    }
}

void lcd_fill_circle(uint16_t x, uint16_t y, uint16_t radius, uint16_t color)
{
    int32_t a = 0, b = radius;
    int32_t d = 3 - 2 * radius;

    while (a <= b) {
        lcd_draw_line(x - a, y + b, x + a, y + b, color);
        lcd_draw_line(x - a, y - b, x + a, y - b, color);
        lcd_draw_line(x - b, y + a, x + b, y + a, color);
        lcd_draw_line(x - b, y - a, x + b, y - a, color);

        if (d < 0) {
            d = d + 4 * a + 6;
        } else {
            d = d + 4 * (a - b) + 10;
            b--;
        }
        a++;
    }
}

void lcd_draw_image(uint16_t x, uint16_t y, uint16_t width, uint16_t height, const uint8_t *data)
{
    if (x >= LCD_WIDTH || y >= LCD_HEIGHT || width == 0 || height == 0) {
        return;
    }

    uint16_t x2 = (x + width - 1) < LCD_WIDTH ? (x + width - 1) : (LCD_WIDTH - 1);
    uint16_t y2 = (y + height - 1) < LCD_HEIGHT ? (y + height - 1) : (LCD_HEIGHT - 1);

    lcd_set_zone(x, x2, y, y2);
    lcd_draw_start();

    uint32_t line_size = width * 2;
    uint32_t display_width = (uint32_t)(x2 - x + 1);
    uint32_t display_height = (uint32_t)(y2 - y + 1);

    for (uint32_t i = 0; i < display_height; i++) {
        uint32_t src_offset = i * line_size + ((uint32_t)(x2 - x) * 2);
        lcd_draw_buf((uint8_t *)(data + src_offset), display_width * 2);
    }
}
