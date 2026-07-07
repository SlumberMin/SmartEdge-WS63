#include "gesture_paj7620.h"

#include <stdio.h>

#include "gpio.h"
#include "i2c.h"
#include "pinctrl.h"
#include "soc_osal.h"

#ifndef CONFIG_GESTURE_ENABLE
#define CONFIG_GESTURE_ENABLE 0
#endif

#ifndef CONFIG_GESTURE_I2C_BAUDRATE
#define CONFIG_GESTURE_I2C_BAUDRATE 100000
#endif

#ifndef CONFIG_GESTURE_INT_PIN
#define CONFIG_GESTURE_INT_PIN 12
#endif

#ifndef CONFIG_GESTURE_USE_INT_PIN
#define CONFIG_GESTURE_USE_INT_PIN 0
#endif

#ifndef CONFIG_GESTURE_DEBUG_ENABLE
#define CONFIG_GESTURE_DEBUG_ENABLE 0
#endif

#ifndef CONFIG_TOUCH_I2C_BUS_ID
#define CONFIG_TOUCH_I2C_BUS_ID 1
#endif

#ifndef CONFIG_TOUCH_I2C_SCL_PIN
#define CONFIG_TOUCH_I2C_SCL_PIN 16
#endif

#ifndef CONFIG_TOUCH_I2C_SDA_PIN
#define CONFIG_TOUCH_I2C_SDA_PIN 15
#endif

#define PAJ7620_ADDR                    0x73
#define PAJ7620_REG_BANK_SEL            0xEF
#define PAJ7620_BANK_0                  0x00
#define PAJ7620_BANK_1                  0x01
#define PAJ7620_REG_PART_ID_0           0x00
#define PAJ7620_REG_PART_ID_1           0x01
#define PAJ7620_PART_ID_0               0x20
#define PAJ7620_PART_ID_1               0x76
#define PAJ7620_REG_GES_RESULT          0x43
#define PAJ7620_NEAR_MODE_REG           0x65
#define PAJ7620_NEAR_MODE_VALUE         0x12
#define PAJ7620_I2C_PIN_MODE            2
#define PAJ7620_LOG_THROTTLE_COUNT      40

#define PAJ7620_FLAG_UP                 0x0001U
#define PAJ7620_FLAG_DOWN               0x0002U
#define PAJ7620_FLAG_LEFT               0x0004U
#define PAJ7620_FLAG_RIGHT              0x0008U
#define PAJ7620_FLAG_FORWARD            0x0010U
#define PAJ7620_FLAG_BACKWARD           0x0020U
#define PAJ7620_FLAG_CLOCKWISE          0x0040U
#define PAJ7620_FLAG_COUNTER_CLOCKWISE  0x0080U
#define PAJ7620_FLAG_WAVE               0x0100U

static const uint8_t g_paj7620_init_regs[][2] = {
    {0xEF, 0x00}, {0x32, 0x29}, {0x33, 0x01}, {0x34, 0x00}, {0x35, 0x01}, {0x36, 0x00}, {0x37, 0x07},
    {0x38, 0x17}, {0x39, 0x06}, {0x3A, 0x12}, {0x3F, 0x00}, {0x40, 0x02}, {0x41, 0xFF}, {0x42, 0x01},
    {0x46, 0x2D}, {0x47, 0x0F}, {0x48, 0x3C}, {0x49, 0x00}, {0x4A, 0x1E}, {0x4B, 0x00}, {0x4C, 0x20},
    {0x4D, 0x00}, {0x4E, 0x1A}, {0x4F, 0x14}, {0x50, 0x00}, {0x51, 0x10}, {0x52, 0x00}, {0x5C, 0x02},
    {0x5D, 0x00}, {0x5E, 0x10}, {0x5F, 0x3F}, {0x60, 0x27}, {0x61, 0x28}, {0x62, 0x00}, {0x63, 0x03},
    {0x64, 0xF7}, {0x65, 0x03}, {0x66, 0xD9}, {0x67, 0x03}, {0x68, 0x01}, {0x69, 0xC8}, {0x6A, 0x40},
    {0x6D, 0x04}, {0x6E, 0x00}, {0x6F, 0x00}, {0x70, 0x80}, {0x71, 0x00}, {0x72, 0x00}, {0x73, 0x00},
    {0x74, 0xF0}, {0x75, 0x00}, {0x80, 0x42}, {0x81, 0x44}, {0x82, 0x04}, {0x83, 0x20}, {0x84, 0x20},
    {0x85, 0x00}, {0x86, 0x10}, {0x87, 0x00}, {0x88, 0x05}, {0x89, 0x18}, {0x8A, 0x10}, {0x8B, 0x01},
    {0x8C, 0x37}, {0x8D, 0x00}, {0x8E, 0xF0}, {0x8F, 0x81}, {0x90, 0x06}, {0x91, 0x06}, {0x92, 0x1E},
    {0x93, 0x0D}, {0x94, 0x0A}, {0x95, 0x0A}, {0x96, 0x0C}, {0x97, 0x05}, {0x98, 0x0A}, {0x99, 0x41},
    {0x9A, 0x14}, {0x9B, 0x0A}, {0x9C, 0x3F}, {0x9D, 0x33}, {0x9E, 0xAE}, {0x9F, 0xF9}, {0xA0, 0x48},
    {0xA1, 0x13}, {0xA2, 0x10}, {0xA3, 0x08}, {0xA4, 0x30}, {0xA5, 0x19}, {0xA6, 0x10}, {0xA7, 0x08},
    {0xA8, 0x24}, {0xA9, 0x04}, {0xAA, 0x1E}, {0xAB, 0x1E}, {0xCC, 0x19}, {0xCD, 0x0B}, {0xCE, 0x13},
    {0xCF, 0x64}, {0xD0, 0x21}, {0xD1, 0x0F}, {0xD2, 0x88}, {0xE0, 0x01}, {0xE1, 0x04}, {0xE2, 0x41},
    {0xE3, 0xD6}, {0xE4, 0x00}, {0xE5, 0x0C}, {0xE6, 0x0A}, {0xE7, 0x00}, {0xE8, 0x00}, {0xE9, 0x00},
    {0xEE, 0x07}, {0xEF, 0x01}, {0x00, 0x1E}, {0x01, 0x1E}, {0x02, 0x0F}, {0x03, 0x10}, {0x04, 0x02},
    {0x05, 0x00}, {0x06, 0xB0}, {0x07, 0x04}, {0x08, 0x0D}, {0x09, 0x0E}, {0x0A, 0x9C}, {0x0B, 0x04},
    {0x0C, 0x05}, {0x0D, 0x0F}, {0x0E, 0x02}, {0x0F, 0x12}, {0x10, 0x02}, {0x11, 0x02}, {0x12, 0x00},
    {0x13, 0x01}, {0x14, 0x05}, {0x15, 0x07}, {0x16, 0x05}, {0x17, 0x07}, {0x18, 0x01}, {0x19, 0x04},
    {0x1A, 0x05}, {0x1B, 0x0C}, {0x1C, 0x2A}, {0x1D, 0x01}, {0x1E, 0x00}, {0x21, 0x00}, {0x22, 0x00},
    {0x23, 0x00}, {0x25, 0x01}, {0x26, 0x00}, {0x27, 0x39}, {0x28, 0x7F}, {0x29, 0x08}, {0x30, 0x03},
    {0x31, 0x00}, {0x32, 0x1A}, {0x33, 0x1A}, {0x34, 0x07}, {0x35, 0x07}, {0x36, 0x01}, {0x37, 0xFF},
    {0x38, 0x36}, {0x39, 0x07}, {0x3A, 0x00}, {0x3E, 0xFF}, {0x3F, 0x00}, {0x40, 0x77}, {0x41, 0x40},
    {0x42, 0x00}, {0x43, 0x30}, {0x44, 0xA0}, {0x45, 0x5C}, {0x46, 0x00}, {0x47, 0x00}, {0x48, 0x58},
    {0x4A, 0x1E}, {0x4B, 0x1E}, {0x4C, 0x00}, {0x4D, 0x00}, {0x4E, 0xA0}, {0x4F, 0x80}, {0x50, 0x00},
    {0x51, 0x00}, {0x52, 0x00}, {0x53, 0x00}, {0x54, 0x00}, {0x57, 0x80}, {0x59, 0x10}, {0x5A, 0x08},
    {0x5B, 0x94}, {0x5C, 0xE8}, {0x5D, 0x08}, {0x5E, 0x3D}, {0x5F, 0x99}, {0x60, 0x45}, {0x61, 0x40},
    {0x63, 0x2D}, {0x64, 0x02}, {0x65, 0x96}, {0x66, 0x00}, {0x67, 0x97}, {0x68, 0x01}, {0x69, 0xCD},
    {0x6A, 0x01}, {0x6B, 0xB0}, {0x6C, 0x04}, {0x6D, 0x2C}, {0x6E, 0x01}, {0x6F, 0x32}, {0x71, 0x00},
    {0x72, 0x01}, {0x73, 0x35}, {0x74, 0x00}, {0x75, 0x33}, {0x76, 0x31}, {0x77, 0x01}, {0x7C, 0x84},
    {0x7D, 0x03}, {0x7E, 0x01}
};

static bool g_paj_ready = false;
static char g_paj_status[64] = "PAJ idle";
static uint8_t g_paj_read_fail_count = 0;

static void paj_debug(const char *fmt, uint32_t a, uint32_t b, uint32_t c)
{
#if CONFIG_GESTURE_DEBUG_ENABLE
    osal_printk(fmt, a, b, c);
#else
    (void)fmt;
    (void)a;
    (void)b;
    (void)c;
#endif
}

static errcode_t paj_write_reg(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = { reg, value };
    i2c_data_t data = {
        .send_buf = buf,
        .send_len = sizeof(buf),
        .receive_buf = NULL,
        .receive_len = 0
    };

    return uapi_i2c_master_write(CONFIG_TOUCH_I2C_BUS_ID, PAJ7620_ADDR, &data);
}

static errcode_t paj_read_regs(uint8_t reg, uint8_t *buf, uint32_t len)
{
    i2c_data_t data = {
        .send_buf = &reg,
        .send_len = 1,
        .receive_buf = buf,
        .receive_len = len
    };

    if (buf == NULL || len == 0U) {
        return ERRCODE_INVALID_PARAM;
    }
    return uapi_i2c_master_writeread(CONFIG_TOUCH_I2C_BUS_ID, PAJ7620_ADDR, &data);
}

static errcode_t paj_select_bank(uint8_t bank)
{
    if (bank != PAJ7620_BANK_0 && bank != PAJ7620_BANK_1) {
        return ERRCODE_INVALID_PARAM;
    }
    return paj_write_reg(PAJ7620_REG_BANK_SEL, bank);
}

static void paj_int_init(void)
{
#if CONFIG_GESTURE_USE_INT_PIN
    uapi_pin_set_mode(CONFIG_GESTURE_INT_PIN, HAL_PIO_FUNC_GPIO);
    uapi_pin_set_pull(CONFIG_GESTURE_INT_PIN, PIN_PULL_TYPE_UP);
    uapi_gpio_set_dir(CONFIG_GESTURE_INT_PIN, GPIO_DIRECTION_INPUT);
    osal_msleep(5);
#endif
}

static bool paj_int_active(void)
{
#if CONFIG_GESTURE_USE_INT_PIN
    return uapi_gpio_get_val(CONFIG_GESTURE_INT_PIN) == GPIO_LEVEL_LOW;
#else
    return true;
#endif
}

static paj7620_gesture_t paj_flags_to_gesture(uint16_t flags)
{
    if ((flags & PAJ7620_FLAG_UP) != 0U) {
        return PAJ7620_GESTURE_UP;
    }
    if ((flags & PAJ7620_FLAG_DOWN) != 0U) {
        return PAJ7620_GESTURE_DOWN;
    }
    if ((flags & PAJ7620_FLAG_LEFT) != 0U) {
        return PAJ7620_GESTURE_LEFT;
    }
    if ((flags & PAJ7620_FLAG_RIGHT) != 0U) {
        return PAJ7620_GESTURE_RIGHT;
    }
    if ((flags & PAJ7620_FLAG_FORWARD) != 0U) {
        return PAJ7620_GESTURE_FORWARD;
    }
    if ((flags & PAJ7620_FLAG_BACKWARD) != 0U) {
        return PAJ7620_GESTURE_BACKWARD;
    }
    if ((flags & PAJ7620_FLAG_CLOCKWISE) != 0U) {
        return PAJ7620_GESTURE_CLOCKWISE;
    }
    if ((flags & PAJ7620_FLAG_COUNTER_CLOCKWISE) != 0U) {
        return PAJ7620_GESTURE_COUNTER_CLOCKWISE;
    }
    if ((flags & PAJ7620_FLAG_WAVE) != 0U) {
        return PAJ7620_GESTURE_WAVE;
    }
    return PAJ7620_GESTURE_NONE;
}

errcode_t paj7620_init(void)
{
#if CONFIG_GESTURE_ENABLE
    uint8_t part_id[2] = {0};
    uint32_t i;
    errcode_t ret;

    uapi_pin_set_mode(CONFIG_TOUCH_I2C_SCL_PIN, PAJ7620_I2C_PIN_MODE);
    uapi_pin_set_mode(CONFIG_TOUCH_I2C_SDA_PIN, PAJ7620_I2C_PIN_MODE);
    uapi_pin_set_pull(CONFIG_TOUCH_I2C_SCL_PIN, PIN_PULL_TYPE_UP);
    uapi_pin_set_pull(CONFIG_TOUCH_I2C_SDA_PIN, PIN_PULL_TYPE_UP);
    paj_int_init();

    ret = uapi_i2c_master_init(CONFIG_TOUCH_I2C_BUS_ID, CONFIG_GESTURE_I2C_BAUDRATE, 0);
    if (ret != ERRCODE_SUCC) {
        osal_printk("[paj7620] i2c init ret=0x%x, continue with shared bus\r\n", ret);
    }

    osal_msleep(1);
    ret = paj_select_bank(PAJ7620_BANK_0);
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ no ack 0x%08X", (unsigned int)ret);
        g_paj_ready = false;
        return ret;
    }

    ret = paj_read_regs(PAJ7620_REG_PART_ID_0, part_id, sizeof(part_id));
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ id read fail");
        g_paj_ready = false;
        return ret;
    }
    osal_printk("[paj7620] part id=0x%02x 0x%02x baud=%u\r\n",
        part_id[0], part_id[1], (unsigned int)CONFIG_GESTURE_I2C_BAUDRATE);
    if (part_id[0] != PAJ7620_PART_ID_0 || part_id[1] != PAJ7620_PART_ID_1) {
        (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ id fail %02X%02X", part_id[0], part_id[1]);
        g_paj_ready = false;
        return ERRCODE_FAIL;
    }

    for (i = 0; i < (sizeof(g_paj7620_init_regs) / sizeof(g_paj7620_init_regs[0])); i++) {
        ret = paj_write_reg(g_paj7620_init_regs[i][0], g_paj7620_init_regs[i][1]);
        if (ret != ERRCODE_SUCC) {
            osal_printk("[paj7620] init reg fail index=%u reg=0x%02x val=0x%02x ret=0x%x\r\n",
                (unsigned int)i, g_paj7620_init_regs[i][0], g_paj7620_init_regs[i][1], (unsigned int)ret);
            (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ init fail %lu", (unsigned long)i);
            g_paj_ready = false;
            return ret;
        }
    }

    ret = paj_select_bank(PAJ7620_BANK_1);
    if (ret == ERRCODE_SUCC) {
        ret = paj_write_reg(PAJ7620_NEAR_MODE_REG, PAJ7620_NEAR_MODE_VALUE);
    }
    if (ret == ERRCODE_SUCC) {
        ret = paj_select_bank(PAJ7620_BANK_0);
    }
    if (ret != ERRCODE_SUCC) {
        (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ near fail");
        g_paj_ready = false;
        return ret;
    }

    g_paj_read_fail_count = 0;
    g_paj_ready = true;
    (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ ready 20 76");
    osal_printk("[paj7620] init done\r\n");
    return ERRCODE_SUCC;
#else
    g_paj_ready = false;
    (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ disabled");
    return ERRCODE_SUCC;
#endif
}

errcode_t paj7620_read_gesture(paj7620_gesture_t *gesture)
{
#if CONFIG_GESTURE_ENABLE
    uint8_t gesture_buf[2] = {0};
    uint16_t flags;
    errcode_t ret;

    if (gesture == NULL) {
        return ERRCODE_INVALID_PARAM;
    }
    *gesture = PAJ7620_GESTURE_NONE;
    if (!g_paj_ready) {
        ret = paj7620_init();
        if (ret != ERRCODE_SUCC) {
            return ret;
        }
    }
    if (!paj_int_active()) {
        (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ wait int");
        return ERRCODE_SUCC;
    }

    ret = paj_read_regs(PAJ7620_REG_GES_RESULT, gesture_buf, sizeof(gesture_buf));
    if (ret != ERRCODE_SUCC) {
        if (g_paj_read_fail_count++ == 0U || g_paj_read_fail_count >= PAJ7620_LOG_THROTTLE_COUNT) {
            osal_printk("[paj7620] read gesture fail ret=0x%x\r\n", (unsigned int)ret);
            g_paj_read_fail_count = 1U;
        }
        (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ read fail");
        return ret;
    }
    g_paj_read_fail_count = 0;
    flags = (uint16_t)(((uint16_t)gesture_buf[1] << 8) | gesture_buf[0]);
    *gesture = paj_flags_to_gesture(flags);
    if (*gesture != PAJ7620_GESTURE_NONE) {
        (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ %s 0x%04X",
            paj7620_gesture_name(*gesture), flags);
        osal_printk("[paj7620] gesture %s flags=0x%04x\r\n", paj7620_gesture_name(*gesture), flags);
    } else {
        (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ none");
        paj_debug("[paj7620] no gesture flags=0x%04x\r\n", flags, 0, 0);
    }
    return ERRCODE_SUCC;
#else
    if (gesture != NULL) {
        *gesture = PAJ7620_GESTURE_NONE;
    }
    (void)snprintf(g_paj_status, sizeof(g_paj_status), "PAJ disabled");
    return ERRCODE_SUCC;
#endif
}

bool paj7620_is_ready(void)
{
    return g_paj_ready;
}

const char *paj7620_status_text(void)
{
    return g_paj_status;
}

const char *paj7620_gesture_name(paj7620_gesture_t gesture)
{
    switch (gesture) {
        case PAJ7620_GESTURE_UP:
            return "Up";
        case PAJ7620_GESTURE_DOWN:
            return "Down";
        case PAJ7620_GESTURE_LEFT:
            return "Left";
        case PAJ7620_GESTURE_RIGHT:
            return "Right";
        case PAJ7620_GESTURE_FORWARD:
            return "Forward";
        case PAJ7620_GESTURE_BACKWARD:
            return "Backward";
        case PAJ7620_GESTURE_CLOCKWISE:
            return "Clockwise";
        case PAJ7620_GESTURE_COUNTER_CLOCKWISE:
            return "Counter";
        case PAJ7620_GESTURE_WAVE:
            return "Wave";
        case PAJ7620_GESTURE_NONE:
        default:
            return "None";
    }
}
