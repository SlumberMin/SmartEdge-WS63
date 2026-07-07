/**
 * @file   ws2812.h
 * @brief  WS2812B RGB灯带驱动 (单线协议, bit-bang)
 *
 * 硬件: 30灯WS2812B灯带, 数据线接GPIO8
 * 协议: 高位先发, GRB顺序, 复位>50μs
 */

#ifndef WS2812_H
#define WS2812_H

#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 默认灯珠数量, 可通过Kconfig覆盖 */
#ifdef CONFIG_IICZM_WS2812_LED_COUNT
#define WS2812_LED_COUNT    CONFIG_IICZM_WS2812_LED_COUNT
#endif
#ifndef WS2812_LED_COUNT
#define WS2812_LED_COUNT    30
#endif

/* 单个灯珠颜色 (GRB顺序) */
typedef struct {
    uint8_t g;
    uint8_t r;
    uint8_t b;
} ws2812_color_t;

/* 预定义颜色 */
#define WS2812_COLOR_RED      ((ws2812_color_t){0, 255, 0})
#define WS2812_COLOR_GREEN    ((ws2812_color_t){255, 0, 0})
#define WS2812_COLOR_BLUE     ((ws2812_color_t){0, 0, 255})
#define WS2812_COLOR_WHITE    ((ws2812_color_t){255, 255, 255})
#define WS2812_COLOR_YELLOW   ((ws2812_color_t){255, 255, 0})
#define WS2812_COLOR_CYAN     ((ws2812_color_t){255, 0, 255})
#define WS2812_COLOR_PURPLE   ((ws2812_color_t){0, 255, 255})
#define WS2812_COLOR_OFF      ((ws2812_color_t){0, 0, 0})

/**
 * @brief 初始化WS2812 GPIO引脚
 * @param data_pin 数据引脚号 (默认GPIO8)
 * @return ERRCODE_SUCC 成功
 */
errcode_t ws2812_init(uint8_t data_pin);

/**
 * @brief 设置单个灯珠颜色 (不立即刷新)
 * @param index 灯珠索引 (0~WS2812_LED_COUNT-1)
 * @param color 颜色值
 */
void ws2812_set_pixel(uint16_t index, ws2812_color_t color);

/**
 * @brief 设置所有灯珠为同一颜色 (不立即刷新)
 * @param color 颜色值
 */
void ws2812_fill(ws2812_color_t color);

/**
 * @brief 清除所有灯珠颜色 (不立即刷新)
 */
void ws2812_clear(void);

/**
 * @brief 连续发送全灭帧, 用于纠正灯带前一次数据错位后尾部残留。
 */
void ws2812_clear_show(void);

/**
 * @brief 将缓冲区数据发送到灯带 (刷新显示)
 *
 * 调用后内部自动插入>50μs复位脉冲
 */
void ws2812_show(void);

/**
 * @brief 设置亮度 (全局缩放)
 * @param brightness 0~255
 */
void ws2812_set_brightness(uint8_t brightness);

#ifdef __cplusplus
}
#endif

#endif /* WS2812_H */
