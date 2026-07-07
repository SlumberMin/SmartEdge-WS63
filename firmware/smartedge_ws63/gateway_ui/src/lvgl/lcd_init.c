#include "pinctrl.h"
#include "spi.h"
#include "gpio.h"
#include "pwm.h"
#include "soc_osal.h"
#include "app_init.h"
#include "stdint.h"
#include "lcd_init.h"
#include "lcd_display.h"

#define SPI_SLAVE_NUM 1
#define SPI_CLK_POLARITY 0
#define SPI_CLK_PHASE 0
#define SPI_FRAME_FORMAT 0
#define SPI_FRAME_SIZE_8 HAL_SPI_FRAME_SIZE_8
#define SPI_TMOD 0
#define SPI_WAIT_CYCLES 0x10

#define CONFIG_SPI_MASTER_PIN_MODE PIN_MODE_3

#ifndef CONFIG_LCD_BL_PWM_CHANNEL
#define CONFIG_LCD_BL_PWM_CHANNEL 2
#endif

#ifndef CONFIG_LCD_BL_PWM_GROUP_ID
#define CONFIG_LCD_BL_PWM_GROUP_ID 2
#endif

#define LCD_BL_PWM_PERIOD_CYC 1000U

spi_xfer_data_t lcd_spi_data = {
    .tx_buff = NULL,
    .tx_bytes = 0,
    .rx_buff = NULL,
    .rx_bytes = 0,
};

static spi_attr_t lcd_spi_config = {0};
static spi_extra_attr_t lcd_spi_ext_config = {0};
static bool g_lcd_bl_pwm_ready = false;
static uint8_t g_lcd_bl_brightness = 80;

static void lcd_backlight_gpio_on(void)
{
    uapi_pin_set_mode(CONFIG_LCD_BL_PIN, PIN_MODE_0);
    uapi_gpio_set_dir(CONFIG_LCD_BL_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(CONFIG_LCD_BL_PIN, GPIO_LEVEL_HIGH);
}

static void lcd_backlight_off(void)
{
    if (g_lcd_bl_pwm_ready) {
#ifdef CONFIG_PWM_USING_V151
        (void)uapi_pwm_stop_group(CONFIG_LCD_BL_PWM_GROUP_ID);
#else
        (void)uapi_pwm_stop(CONFIG_LCD_BL_PWM_CHANNEL);
#endif
    }
    uapi_pin_set_mode(CONFIG_LCD_BL_PIN, PIN_MODE_0);
    uapi_gpio_set_dir(CONFIG_LCD_BL_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(CONFIG_LCD_BL_PIN, GPIO_LEVEL_LOW);
}

static void lcd_backlight_pwm_init(void)
{
    pwm_config_t cfg = {0};
    uint8_t channel = (uint8_t)CONFIG_LCD_BL_PWM_CHANNEL;
    errcode_t ret;

    cfg.low_time = LCD_BL_PWM_PERIOD_CYC - ((LCD_BL_PWM_PERIOD_CYC * g_lcd_bl_brightness) / 100U);
    cfg.high_time = (LCD_BL_PWM_PERIOD_CYC * g_lcd_bl_brightness) / 100U;
    cfg.offset_time = 0;
    cfg.cycles = 0xFF;
    cfg.repeat = true;

    ret = uapi_pwm_init();
    if (ret == ERRCODE_SUCC) {
        ret = uapi_pwm_open(CONFIG_LCD_BL_PWM_CHANNEL, &cfg);
    }
#ifdef CONFIG_PWM_USING_V151
    if (ret == ERRCODE_SUCC) {
        ret = uapi_pwm_set_group(CONFIG_LCD_BL_PWM_GROUP_ID, &channel, 1);
        if (ret != ERRCODE_SUCC) {
            (void)uapi_pwm_clear_group(CONFIG_LCD_BL_PWM_GROUP_ID);
            ret = uapi_pwm_set_group(CONFIG_LCD_BL_PWM_GROUP_ID, &channel, 1);
        }
    }
#endif
    g_lcd_bl_pwm_ready = (ret == ERRCODE_SUCC);
    if (g_lcd_bl_pwm_ready) {
        osal_printk("LCD backlight PWM ready gpio=%d channel=%d group=%d\r\n",
            CONFIG_LCD_BL_PIN, CONFIG_LCD_BL_PWM_CHANNEL, CONFIG_LCD_BL_PWM_GROUP_ID);
    } else {
        osal_printk("LCD backlight PWM init fail ret=0x%x, fallback GPIO high\r\n", ret);
        lcd_backlight_gpio_on();
    }
}

void lcd_backlight_set_brightness(uint8_t percent)
{
    pwm_config_t cfg;
    uint32_t high_time;
    errcode_t ret;

    if (percent > 100U) {
        percent = 100U;
    }
    g_lcd_bl_brightness = percent;

    if (percent == 0U) {
        lcd_backlight_off();
        return;
    }

    if (!g_lcd_bl_pwm_ready) {
        lcd_backlight_gpio_on();
        osal_printk("LCD backlight brightness fallback gpio=%d percent=%u\r\n",
            CONFIG_LCD_BL_PIN, (unsigned int)percent);
        return;
    }

    high_time = (LCD_BL_PWM_PERIOD_CYC * (uint32_t)percent) / 100U;
    cfg.low_time = LCD_BL_PWM_PERIOD_CYC - high_time;
    cfg.high_time = high_time;
    cfg.offset_time = 0;
    cfg.cycles = 0xFF;
    cfg.repeat = true;
    ret = uapi_pwm_update_cfg(CONFIG_LCD_BL_PWM_CHANNEL, &cfg);
    if (ret != ERRCODE_SUCC) {
        osal_printk("LCD backlight PWM update fail ret=0x%x percent=%u\r\n", ret, (unsigned int)percent);
        lcd_backlight_gpio_on();
        return;
    }
    uapi_pin_set_mode(CONFIG_LCD_BL_PIN, PIN_MODE_1);
#ifdef CONFIG_PWM_USING_V151
    ret = uapi_pwm_start_group(CONFIG_LCD_BL_PWM_GROUP_ID);
#else
    ret = uapi_pwm_start(CONFIG_LCD_BL_PWM_CHANNEL);
#endif
    if (ret != ERRCODE_SUCC) {
        osal_printk("LCD backlight PWM start fail ret=0x%x percent=%u\r\n", ret, (unsigned int)percent);
        lcd_backlight_gpio_on();
        return;
    }
    osal_printk("LCD backlight brightness %u%%\r\n", (unsigned int)percent);
}

uint8_t lcd_backlight_get_brightness(void)
{
    return g_lcd_bl_brightness;
}

void lcd_cmd_mode(void)
{
    uapi_gpio_set_val(CONFIG_LCD_RS_PIN, GPIO_LEVEL_LOW);
}

void lcd_data_mode(void)
{
    uapi_gpio_set_val(CONFIG_LCD_RS_PIN, GPIO_LEVEL_HIGH);
}

void lcd_cs_low(void)
{
    uapi_gpio_set_val(CONFIG_LCD_CS_PIN, GPIO_LEVEL_LOW);
}

void lcd_cs_high(void)
{
    uapi_gpio_set_val(CONFIG_LCD_CS_PIN, GPIO_LEVEL_HIGH);
}

static void lcd_rst_pin_init(void)
{
    uapi_pin_set_mode(CONFIG_LCD_RST_PIN, PIN_MODE_0);
    uapi_pin_set_mode(CONFIG_LCD_RS_PIN, PIN_MODE_0);
    uapi_pin_set_mode(CONFIG_LCD_CS_PIN, PIN_MODE_0);
    uapi_gpio_set_dir(CONFIG_LCD_RST_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_dir(CONFIG_LCD_RS_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_dir(CONFIG_LCD_CS_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(CONFIG_LCD_RST_PIN, GPIO_LEVEL_LOW);
    uapi_gpio_set_val(CONFIG_LCD_CS_PIN, GPIO_LEVEL_HIGH);
    osal_msleep(50);
    uapi_gpio_set_val(CONFIG_LCD_RST_PIN, GPIO_LEVEL_HIGH);
    osal_msleep(100);
}

static void lcd_spi_init_pin(void)
{
    uapi_pin_set_mode(CONFIG_LCD_SPI_DATA_PIN, CONFIG_SPI_MASTER_PIN_MODE);
    uapi_pin_set_mode(CONFIG_LCD_CS_PIN, CONFIG_SPI_MASTER_PIN_MODE);
    uapi_pin_set_mode(CONFIG_LCD_SPI_CLK_PIN, CONFIG_SPI_MASTER_PIN_MODE);
}

static void lcd_spi_master_init_config(void)
{
    lcd_spi_config.is_slave = false;
    lcd_spi_config.slave_num = SPI_SLAVE_NUM;
    lcd_spi_config.bus_clk = SPI_CLK_FREQ;
    lcd_spi_config.freq_mhz = CONFIG_LCD_SPI_FREQ;
    lcd_spi_config.clk_polarity = SPI_CLK_POLARITY;
    lcd_spi_config.clk_phase = SPI_CLK_PHASE;
    lcd_spi_config.frame_format = SPI_FRAME_FORMAT;
    lcd_spi_config.spi_frame_format = HAL_SPI_FRAME_FORMAT_STANDARD;
    lcd_spi_config.frame_size = SPI_FRAME_SIZE_8;
    lcd_spi_config.tmod = SPI_TMOD;
    lcd_spi_config.sste = 0;

    lcd_spi_ext_config.qspi_param.wait_cycles = SPI_WAIT_CYCLES;

    if (uapi_spi_init(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_config, &lcd_spi_ext_config) != ERRCODE_SUCC) {
        osal_printk("LCD SPI init failed!\r\n");
    }

    osal_printk("LCD SPI using polling mode (DMA disabled to avoid conflict with WiFi)\r\n");
}

static int lcd_drv_find_begin(uint8_t *begin, uint8_t *end, int pos)
{
    uint8_t *p = &begin[pos];
    while ((p + 3) < end) {
        if (((p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]) == LCD_CMD_BEGIN_FLAG) {
            return (&p[4] - begin);
        }
        p++;
    }
    return -1;
}

static int lcd_drv_find_end(uint8_t *begin, uint8_t *end, int pos)
{
    uint8_t *p = &begin[pos];
    while ((p + 3) < end) {
        if ((uint32_t)((p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]) == LCD_CMD_END_FLAG) {
            return (&p[0] - begin);
        }
        p++;
    }
    return -1;
}

void lcd_send_cmd_list(uint8_t *cmd_list, int cmd_cnt)
{
    int i;
    uint8_t *p8;
    for (i = 0; i < cmd_cnt;) {
        int cnt = 0;

        int begin = lcd_drv_find_begin(cmd_list, &cmd_list[cmd_cnt], i);
        if (begin == -1) {
            break;
        }

        int end = lcd_drv_find_end(cmd_list, &cmd_list[cmd_cnt], begin);
        if (end == -1) {
            break;
        }

        p8 = (uint8_t *)&cmd_list[begin];
        cnt = end - begin - 1;

        if ((uint32_t)((p8[0] << 24) | (p8[1] << 16) | (p8[2] << 8) | p8[3]) == LCD_CMD_DELAY_FLAG) {
            osal_msleep(p8[4]);
        } else {
            lcd_cmd_mode();
            lcd_cs_low();
            lcd_spi_data.tx_buff = &p8[0];
            lcd_spi_data.tx_bytes = 1;
            uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
            lcd_cs_high();

            if (cnt > 0) {
                lcd_data_mode();
                lcd_cs_low();
                lcd_spi_data.tx_buff = &p8[1];
                lcd_spi_data.tx_bytes = cnt;
                uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
                lcd_cs_high();
            }
        }
        i = end + 4;
    }
}

const uint8_t __attribute__((aligned(4))) LCD_SPI_WS63_CMDLIST[] = {
    LCDV427_BEGIN_, 0x36, 0x48, LCDV427_END_,
    LCDV427_BEGIN_, 0x3A, 0x05, LCDV427_END_,
    LCDV427_BEGIN_, 0x11, LCDV427_END_,
    LCDV427_BEGIN_, LCDV427_REGFLAG_DELAY, 120, LCDV427_END_,
    LCDV427_BEGIN_, 0x29, LCDV427_END_,
    LCDV427_BEGIN_, LCDV427_REGFLAG_DELAY, 20, LCDV427_END_,
};

const uint16_t LCD_SPI_WS63_CMDLIST_LENGTH = sizeof(LCD_SPI_WS63_CMDLIST) / sizeof(uint8_t);

void lcd_set_direction(lcd_direction_t dir)
{
    uint8_t madctl_val = 0x00;

    switch (dir) {
        case LCD_DIR_NORMAL:
            madctl_val = 0x48;
            break;
        case LCD_DIR_ROTATE_90:
            madctl_val = 0x28;
            break;
        case LCD_DIR_ROTATE_180:
            madctl_val = 0x88;
            break;
        case LCD_DIR_ROTATE_270:
            madctl_val = 0xE8;
            break;
        case LCD_DIR_MIRROR:
            madctl_val = 0xC8;
            break;
        case LCD_DIR_MIRROR_ROTATE_90:
            madctl_val = 0xA8;
            break;
        default:
            madctl_val = 0x48;
            break;
    }

    uint8_t cmd = 0x36;
    lcd_cmd_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &cmd;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();

    lcd_data_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &madctl_val;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();
}

void lcd_power_on(void)
{
    uint8_t cmd = 0x11;
    lcd_cmd_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &cmd;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();
    osal_msleep(120);

    cmd = 0x29;
    lcd_cmd_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &cmd;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();
    osal_msleep(20);
}

void lcd_power_off(void)
{
    uint8_t cmd = 0x28;
    lcd_cmd_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &cmd;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();
    osal_msleep(20);

    cmd = 0x10;
    lcd_cmd_mode();
    lcd_cs_low();
    lcd_spi_data.tx_buff = &cmd;
    lcd_spi_data.tx_bytes = 1;
    uapi_spi_master_write(CONFIG_LCD_SPI_BUS_ID, &lcd_spi_data, 0xFFFFFFFF);
    lcd_cs_high();
    osal_msleep(120);
}

void lcd_init(void)
{
    uint8_t temp_buffer[500] = {0};

    lcd_backlight_off();
    lcd_rst_pin_init();
    lcd_spi_init_pin();
    lcd_spi_master_init_config();

    osal_msleep(50);

    memcpy(temp_buffer, LCD_SPI_WS63_CMDLIST, LCD_SPI_WS63_CMDLIST_LENGTH);
    lcd_send_cmd_list(temp_buffer, LCD_SPI_WS63_CMDLIST_LENGTH);

    lcd_fill_screen(0x0000);

    lcd_power_on();

    lcd_backlight_pwm_init();
    lcd_backlight_set_brightness(g_lcd_bl_brightness);

    osal_msleep(500);

    osal_printk("LCD WS63 init done!\r\n");
}
