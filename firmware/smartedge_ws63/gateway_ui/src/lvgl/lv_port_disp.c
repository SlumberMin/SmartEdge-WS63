#include "lv_port_disp.h"
#include "lcd_init.h"
#include "lcd_display.h"
#include "soc_osal.h"

static lv_display_t * disp;

static void disp_flush(lv_display_t * display, const lv_area_t * area, uint8_t * px_map)
{
    uint16_t x1 = area->x1;
    uint16_t x2 = area->x2;
    uint16_t y1 = area->y1;
    uint16_t y2 = area->y2;
    uint32_t len = (uint32_t)(x2 - x1 + 1) * (uint32_t)(y2 - y1 + 1) * 2;

    lcd_set_zone(x1, x2, y1, y2);
    lcd_draw_start();
    lcd_draw_buf(px_map, len);

    lv_display_flush_ready(display);
}

void lv_port_disp_init(void)
{
    /*
     * Larger single buffer reduces full-screen flush count noticeably on WS63.
     * Keep it in PARTIAL mode to avoid the RAM cost of a full-frame buffer.
     */
    static uint8_t buf1[LCD_WIDTH * 40 * 2];  /* 19.2KB, 原140行=65.6KB, 省46KB */

    lcd_init();

    disp = lv_display_create(LCD_WIDTH, LCD_HEIGHT);
    if(disp == NULL) {
        osal_printk("LVGL display create failed!\r\n");
        return;
    }

    lv_display_set_buffers(disp, buf1, NULL, sizeof(buf1), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, disp_flush);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565_SWAPPED);
    lv_display_set_dpi(disp, 130);
    lv_display_set_rotation(disp, LV_DISPLAY_ROTATION_0);
    lv_display_set_default(disp);

    osal_printk("LVGL display port initialized, buf=%lu bytes\r\n", (unsigned long)sizeof(buf1));
}

lv_display_t * lv_port_disp_get_display(void)
{
    return disp;
}
