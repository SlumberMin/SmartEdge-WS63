#include "lv_port_indev.h"
#include "touch.h"
#include "lcd_display.h"
#include "soc_osal.h"
#include "errcode.h"

static lv_indev_t * indev;
static uint8_t last_point_num = 0;

static void indev_read(lv_indev_t * indev, lv_indev_data_t * data)
{
    static uint16_t last_x = 0, last_y = 0;
    LV_UNUSED(indev);
    touch_data_t touch_data;
    int ret;

    ret = touch_read_data(&touch_data);
    if(ret != ERRCODE_SUCC || touch_data.point_num == 0) {
        data->state = LV_INDEV_STATE_RELEASED;
        last_point_num = 0;
        return;
    }

    if(touch_data.point_num > 0) {
        uint16_t touch_x = touch_data.points[0].x;
        uint16_t touch_y = touch_data.points[0].y;
        
        data->point.x = LCD_WIDTH - touch_x;
        data->point.y = touch_y;
        data->state = LV_INDEV_STATE_PRESSED;

        last_x = data->point.x;
        last_y = data->point.y;
        last_point_num = touch_data.point_num;
    } else {
        data->point.x = last_x;
        data->point.y = last_y;
        data->state = LV_INDEV_STATE_RELEASED;
        last_point_num = 0;
    }
}

void lv_port_indev_init(void)
{
    touch_init();

    indev = lv_indev_create();
    if(indev == NULL) {
        osal_printk("LVGL input device create failed!\r\n");
        return;
    }

    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, indev_read);

    osal_printk("LVGL input device port initialized!\r\n");
}

lv_indev_t * lv_port_indev_get_indev(void)
{
    return indev;
}