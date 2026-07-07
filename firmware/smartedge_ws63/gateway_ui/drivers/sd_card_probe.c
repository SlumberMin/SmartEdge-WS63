#include "sd_card_probe.h"

#include <stddef.h>
#include <stdio.h>

#include "gpio.h"
#include "lcd_init.h"
#include "pinctrl.h"
#include "soc_osal.h"
#include "tcxo.h"

#ifndef CONFIG_SD_CARD_ENABLE
#define CONFIG_SD_CARD_ENABLE 0
#endif

#ifndef CONFIG_SD_CS_PIN
#define CONFIG_SD_CS_PIN 13
#endif

#ifndef CONFIG_SD_MISO_PIN
#define CONFIG_SD_MISO_PIN 3
#endif

#ifndef CONFIG_LCD_SPI_BUS_ID
#define CONFIG_LCD_SPI_BUS_ID 0
#endif

#ifndef CONFIG_LCD_SPI_DATA_PIN
#define CONFIG_LCD_SPI_DATA_PIN 9
#endif

#ifndef CONFIG_LCD_SPI_CLK_PIN
#define CONFIG_LCD_SPI_CLK_PIN 7
#endif

#define SD_BLOCK_SIZE               512U
#define SD_TOKEN_START_BLOCK        0xFEU
#define SD_TOKEN_DATA_ACCEPTED      0x05U
#define SD_CMD_RETRY_COUNT          12U
#define SD_CMD0_RETRY_COUNT         8U
#define SD_TOKEN_RETRY_COUNT        20000U
#define SD_ACMD41_RETRY_COUNT       200U
#define SD_WRITE_BUSY_RETRY_COUNT   60000U
#define SD_SOFT_SPI_DELAY_US        1U
#define SD_PROBE_RETRY_COOLDOWN_MS  3000U
#define LCD_SPI_PIN_MODE            PIN_MODE_3

static bool g_sd_present = false;
static bool g_sd_ready = false;
static bool g_sd_block_ready = false;
static bool g_sd_is_sdhc = false;
static char g_sd_status[64] = "SD idle";
static uint32_t g_sd_probe_count = 0;
static uint32_t g_sd_sector_count = 0;
static uint32_t g_sd_next_probe_ms = 0;

static uint32_t sd_probe_now_ms(void)
{
    return osal_jiffies_to_msecs(osal_get_jiffies());
}

static bool sd_probe_retry_allowed(void)
{
    uint32_t now = sd_probe_now_ms();

    return g_sd_next_probe_ms == 0U || (int32_t)(now - g_sd_next_probe_ms) >= 0;
}

static void sd_probe_set_retry_cooldown(void)
{
    g_sd_next_probe_ms = sd_probe_now_ms() + SD_PROBE_RETRY_COOLDOWN_MS;
}

static void sd_soft_spi_delay(void)
{
    (void)uapi_tcxo_delay_us(SD_SOFT_SPI_DELAY_US);
}

static void sd_bus_enter(void)
{
    lcd_cs_high();
    uapi_pin_set_mode(CONFIG_SD_CS_PIN, PIN_MODE_0);
    uapi_pin_set_mode(CONFIG_SD_MISO_PIN, PIN_MODE_0);
    uapi_pin_set_mode(CONFIG_LCD_SPI_DATA_PIN, PIN_MODE_0);
    uapi_pin_set_mode(CONFIG_LCD_SPI_CLK_PIN, PIN_MODE_0);
    uapi_gpio_set_dir(CONFIG_SD_CS_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_dir(CONFIG_SD_MISO_PIN, GPIO_DIRECTION_INPUT);
    uapi_gpio_set_dir(CONFIG_LCD_SPI_DATA_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_dir(CONFIG_LCD_SPI_CLK_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(CONFIG_SD_CS_PIN, GPIO_LEVEL_HIGH);
    uapi_gpio_set_val(CONFIG_LCD_SPI_DATA_PIN, GPIO_LEVEL_HIGH);
    uapi_gpio_set_val(CONFIG_LCD_SPI_CLK_PIN, GPIO_LEVEL_LOW);
    sd_soft_spi_delay();
}

static void sd_bus_leave(void)
{
    uapi_gpio_set_val(CONFIG_SD_CS_PIN, GPIO_LEVEL_HIGH);
    uapi_gpio_set_val(CONFIG_LCD_SPI_CLK_PIN, GPIO_LEVEL_LOW);
    uapi_gpio_set_val(CONFIG_LCD_SPI_DATA_PIN, GPIO_LEVEL_HIGH);
    uapi_pin_set_mode(CONFIG_LCD_SPI_DATA_PIN, LCD_SPI_PIN_MODE);
    uapi_pin_set_mode(CONFIG_LCD_SPI_CLK_PIN, LCD_SPI_PIN_MODE);
    sd_soft_spi_delay();
}

static void sd_select(void)
{
    uapi_gpio_set_val(CONFIG_SD_CS_PIN, GPIO_LEVEL_LOW);
    sd_soft_spi_delay();
}

static void sd_deselect(void)
{
    uapi_gpio_set_val(CONFIG_SD_CS_PIN, GPIO_LEVEL_HIGH);
    sd_soft_spi_delay();
}

static errcode_t sd_spi_byte(uint8_t tx, uint8_t *rx)
{
    uint8_t bit;
    uint8_t rx_tmp = 0;

    for (bit = 0x80U; bit != 0U; bit >>= 1) {
        uapi_gpio_set_val(CONFIG_LCD_SPI_DATA_PIN, ((tx & bit) != 0U) ? GPIO_LEVEL_HIGH : GPIO_LEVEL_LOW);
        sd_soft_spi_delay();
        uapi_gpio_set_val(CONFIG_LCD_SPI_CLK_PIN, GPIO_LEVEL_HIGH);
        sd_soft_spi_delay();
        rx_tmp <<= 1;
        if (uapi_gpio_get_val(CONFIG_SD_MISO_PIN) != 0U) {
            rx_tmp |= 1U;
        }
        uapi_gpio_set_val(CONFIG_LCD_SPI_CLK_PIN, GPIO_LEVEL_LOW);
        sd_soft_spi_delay();
    }
    if (rx != NULL) {
        *rx = rx_tmp;
    }
    return ERRCODE_SUCC;
}

static void sd_clock_idle(uint8_t count)
{
    uint8_t i;

    for (i = 0; i < count; i++) {
        (void)sd_spi_byte(0xFF, NULL);
    }
}

static uint8_t sd_send_cmd_raw(uint8_t cmd, uint32_t arg, uint8_t crc)
{
    uint8_t resp = 0xFF;
    uint8_t packet[6];
    uint8_t i;

    packet[0] = (uint8_t)(0x40U | cmd);
    packet[1] = (uint8_t)(arg >> 24);
    packet[2] = (uint8_t)(arg >> 16);
    packet[3] = (uint8_t)(arg >> 8);
    packet[4] = (uint8_t)arg;
    packet[5] = crc;

    for (i = 0; i < sizeof(packet); i++) {
        (void)sd_spi_byte(packet[i], NULL);
    }
    for (i = 0; i < SD_CMD_RETRY_COUNT; i++) {
        (void)sd_spi_byte(0xFF, &resp);
        if ((resp & 0x80U) == 0U) {
            break;
        }
    }
    return resp;
}

static uint8_t sd_send_cmd(uint8_t cmd, uint32_t arg, uint8_t crc)
{
    uint8_t resp;

    sd_select();
    resp = sd_send_cmd_raw(cmd, arg, crc);
    sd_deselect();
    sd_clock_idle(1);
    return resp;
}

static errcode_t sd_read_bytes_after_cmd(uint8_t *buf, uint16_t len)
{
    uint32_t retry;
    uint16_t i;
    uint8_t token = 0xFF;

    for (retry = 0; retry < SD_TOKEN_RETRY_COUNT; retry++) {
        (void)sd_spi_byte(0xFF, &token);
        if (token == SD_TOKEN_START_BLOCK) {
            break;
        }
    }
    if (token != SD_TOKEN_START_BLOCK) {
        osal_printk("[sd] read token timeout token=0x%02X\r\n", token);
        return ERRCODE_FAIL;
    }

    for (i = 0; i < len; i++) {
        if (sd_spi_byte(0xFF, &buf[i]) != ERRCODE_SUCC) {
            return ERRCODE_FAIL;
        }
    }
    (void)sd_spi_byte(0xFF, NULL);
    (void)sd_spi_byte(0xFF, NULL);
    return ERRCODE_SUCC;
}

static uint32_t sd_parse_csd_sector_count(const uint8_t *csd)
{
    uint8_t csd_structure = (uint8_t)((csd[0] >> 6) & 0x03U);

    if (csd_structure == 1U) {
        uint32_t c_size = (((uint32_t)(csd[7] & 0x3FU)) << 16) | ((uint32_t)csd[8] << 8) | csd[9];
        return (c_size + 1U) * 1024U;
    }

    if (csd_structure == 0U) {
        uint32_t read_bl_len = csd[5] & 0x0FU;
        uint32_t c_size = (((uint32_t)(csd[6] & 0x03U)) << 10) | ((uint32_t)csd[7] << 2) |
            ((uint32_t)(csd[8] >> 6) & 0x03U);
        uint32_t c_size_mult = (((uint32_t)(csd[9] & 0x03U)) << 1) | ((uint32_t)(csd[10] >> 7) & 0x01U);
        uint32_t block_len = 1UL << read_bl_len;
        uint32_t block_nr = (c_size + 1U) << (c_size_mult + 2U);
        return (block_nr * block_len) / SD_BLOCK_SIZE;
    }

    return 0;
}

static errcode_t sd_read_csd(void)
{
    uint8_t resp;
    uint8_t csd[16];

    sd_select();
    resp = sd_send_cmd_raw(9, 0, 0xFF);
    if (resp != 0x00U) {
        sd_deselect();
        sd_clock_idle(1);
        osal_printk("[sd] cmd9 fail resp=0x%02X\r\n", resp);
        return ERRCODE_FAIL;
    }
    if (sd_read_bytes_after_cmd(csd, sizeof(csd)) != ERRCODE_SUCC) {
        sd_deselect();
        sd_clock_idle(1);
        return ERRCODE_FAIL;
    }
    sd_deselect();
    sd_clock_idle(1);

    g_sd_sector_count = sd_parse_csd_sector_count(csd);
    osal_printk("[sd] csd=%02X%02X%02X%02X sectors=%u\r\n",
        csd[0], csd[1], csd[2], csd[3], (unsigned)g_sd_sector_count);
    return (g_sd_sector_count > 0U) ? ERRCODE_SUCC : ERRCODE_FAIL;
}

static errcode_t sd_card_full_init(void)
{
    uint8_t i;
    uint8_t resp;
    uint8_t r7[4] = {0};
    uint8_t ocr[4] = {0};
    uint32_t retry;
    bool v2_card = false;

    g_sd_present = false;
    g_sd_ready = false;
    g_sd_block_ready = false;
    g_sd_is_sdhc = false;
    g_sd_sector_count = 0;

    sd_bus_enter();
    sd_clock_idle(16);

    resp = 0xFFU;
    for (i = 0; i < SD_CMD0_RETRY_COUNT; i++) {
        resp = sd_send_cmd(0, 0, 0x95);
        g_sd_present = (resp != 0xFFU);
        osal_printk("[sd] cmd0 attempt=%u resp=0x%02X miso=%u\r\n",
            (unsigned)(i + 1U),
            resp,
            (unsigned)uapi_gpio_get_val(CONFIG_SD_MISO_PIN));
        if (resp == 0x01U) {
            break;
        }
        sd_clock_idle(8);
        osal_msleep(5);
    }
    g_sd_present = (resp != 0xFFU);
    if (resp != 0x01U) {
        (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD CMD0=0x%02X", resp);
        osal_printk("[sd] cmd0 fail resp=0x%02X\r\n", resp);
        sd_bus_leave();
        return ERRCODE_FAIL;
    }

    sd_select();
    resp = sd_send_cmd_raw(8, 0x000001AAUL, 0x87);
    if (resp == 0x01U) {
        for (i = 0; i < sizeof(r7); i++) {
            (void)sd_spi_byte(0xFF, &r7[i]);
        }
        v2_card = (r7[2] == 0x01U && r7[3] == 0xAAU);
    }
    sd_deselect();
    sd_clock_idle(1);
    osal_printk("[sd] cmd8 resp=0x%02X r7=%02X %02X %02X %02X v2=%u\r\n",
        resp, r7[0], r7[1], r7[2], r7[3], v2_card ? 1U : 0U);

    for (retry = 0; retry < SD_ACMD41_RETRY_COUNT; retry++) {
        (void)sd_send_cmd(55, 0, 0xFF);
        resp = sd_send_cmd(41, v2_card ? 0x40000000UL : 0, 0xFF);
        if (resp == 0x00U) {
            break;
        }
        osal_msleep(10);
    }
    if (resp != 0x00U) {
        (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD ACMD41=0x%02X", resp);
        osal_printk("[sd] acmd41 fail resp=0x%02X retry=%u\r\n", resp, (unsigned)retry);
        sd_bus_leave();
        return ERRCODE_FAIL;
    }

    if (v2_card) {
        sd_select();
        resp = sd_send_cmd_raw(58, 0, 0xFF);
        if (resp == 0x00U) {
            for (i = 0; i < sizeof(ocr); i++) {
                (void)sd_spi_byte(0xFF, &ocr[i]);
            }
            g_sd_is_sdhc = ((ocr[0] & 0x40U) != 0U);
        }
        sd_deselect();
        sd_clock_idle(1);
        osal_printk("[sd] cmd58 resp=0x%02X ocr=%02X %02X %02X %02X sdhc=%u\r\n",
            resp, ocr[0], ocr[1], ocr[2], ocr[3], g_sd_is_sdhc ? 1U : 0U);
    }

    if (!g_sd_is_sdhc) {
        resp = sd_send_cmd(16, SD_BLOCK_SIZE, 0xFF);
        if (resp != 0x00U) {
            (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD CMD16=0x%02X", resp);
            osal_printk("[sd] cmd16 fail resp=0x%02X\r\n", resp);
            sd_bus_leave();
            return ERRCODE_FAIL;
        }
    }

    if (sd_read_csd() != ERRCODE_SUCC) {
        (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD CSD fail");
        sd_bus_leave();
        return ERRCODE_FAIL;
    }

    g_sd_ready = true;
    g_sd_block_ready = true;
    (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD %s %uMB",
        g_sd_is_sdhc ? "SDHC" : "SDSC",
        (unsigned)(g_sd_sector_count / 2048U));
    osal_printk("[sd] block ready type=%s sectors=%u status=\"%s\"\r\n",
        g_sd_is_sdhc ? "SDHC" : "SDSC",
        (unsigned)g_sd_sector_count,
        g_sd_status);
    sd_bus_leave();
    return ERRCODE_SUCC;
}

errcode_t sd_card_probe_init(void)
{
#if CONFIG_SD_CARD_ENABLE
    uapi_pin_set_mode(CONFIG_SD_CS_PIN, PIN_MODE_0);
    uapi_gpio_set_dir(CONFIG_SD_CS_PIN, GPIO_DIRECTION_OUTPUT);
    uapi_gpio_set_val(CONFIG_SD_CS_PIN, GPIO_LEVEL_HIGH);
    uapi_pin_set_mode(CONFIG_SD_MISO_PIN, PIN_MODE_0);
    uapi_gpio_set_dir(CONFIG_SD_MISO_PIN, GPIO_DIRECTION_INPUT);
    (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD CS GPIO%u", CONFIG_SD_CS_PIN);
    osal_printk("[sd] init enabled bus=%u cs=%u miso=%u mosi=%u clk=%u\r\n",
        (unsigned)CONFIG_LCD_SPI_BUS_ID,
        (unsigned)CONFIG_SD_CS_PIN,
        (unsigned)CONFIG_SD_MISO_PIN,
        (unsigned)CONFIG_LCD_SPI_DATA_PIN,
        (unsigned)CONFIG_LCD_SPI_CLK_PIN);
    osal_printk("[sd] mode=GPIO soft-spi, shared lcd mosi/clk restored after transfer\r\n");
    osal_printk("[sd] idle levels cs=%u miso=%u\r\n",
        (unsigned)uapi_gpio_get_val(CONFIG_SD_CS_PIN),
        (unsigned)uapi_gpio_get_val(CONFIG_SD_MISO_PIN));
#else
    (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD disabled");
    osal_printk("[sd] init skipped: CONFIG_SD_CARD_ENABLE=0\r\n");
#endif
    return ERRCODE_SUCC;
}

errcode_t sd_card_probe_once(void)
{
#if CONFIG_SD_CARD_ENABLE
    errcode_t ret;

    if (g_sd_block_ready) {
        return ERRCODE_SUCC;
    }
    if (!sd_probe_retry_allowed()) {
        (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD retry cooldown");
        return ERRCODE_FAIL;
    }

    g_sd_probe_count++;
    osal_printk("[sd] probe #%u begin cs=%u miso=%u\r\n",
        (unsigned)g_sd_probe_count,
        (unsigned)uapi_gpio_get_val(CONFIG_SD_CS_PIN),
        (unsigned)uapi_gpio_get_val(CONFIG_SD_MISO_PIN));

    ret = sd_card_full_init();
    osal_printk("[sd] probe #%u done ret=0x%x present=%u ready=%u block=%u status=\"%s\"\r\n",
        (unsigned)g_sd_probe_count,
        (unsigned)ret,
        g_sd_present ? 1U : 0U,
        g_sd_ready ? 1U : 0U,
        g_sd_block_ready ? 1U : 0U,
        g_sd_status);
    if (ret == ERRCODE_SUCC) {
        g_sd_next_probe_ms = 0;
    } else {
        sd_probe_set_retry_cooldown();
    }
    return ret;
#else
    g_sd_present = false;
    g_sd_ready = false;
    g_sd_block_ready = false;
    (void)snprintf(g_sd_status, sizeof(g_sd_status), "SD disabled");
    osal_printk("[sd] probe skipped: CONFIG_SD_CARD_ENABLE=0\r\n");
    return ERRCODE_SUCC;
#endif
}

bool sd_card_is_present(void)
{
    return g_sd_present;
}

bool sd_card_is_ready(void)
{
    return g_sd_ready;
}

bool sd_card_block_ready(void)
{
    return g_sd_block_ready;
}

uint32_t sd_card_sector_count(void)
{
    return g_sd_sector_count;
}

errcode_t sd_card_read_sector(uint32_t sector, uint8_t *buf)
{
#if CONFIG_SD_CARD_ENABLE
    uint8_t resp;
    uint32_t arg;

    if (!g_sd_block_ready || buf == NULL || sector >= g_sd_sector_count) {
        osal_printk("[sd] read sector invalid ready=%u sector=%u count=%u buf=%p\r\n",
            g_sd_block_ready ? 1U : 0U, (unsigned)sector, (unsigned)g_sd_sector_count, buf);
        return ERRCODE_FAIL;
    }

    arg = g_sd_is_sdhc ? sector : (sector * SD_BLOCK_SIZE);
    sd_bus_enter();
    sd_select();
    resp = sd_send_cmd_raw(17, arg, 0xFF);
    if (resp != 0x00U) {
        sd_deselect();
        sd_clock_idle(1);
        sd_bus_leave();
        osal_printk("[sd] cmd17 fail sector=%u arg=%u resp=0x%02X\r\n",
            (unsigned)sector, (unsigned)arg, resp);
        return ERRCODE_FAIL;
    }
    if (sd_read_bytes_after_cmd(buf, SD_BLOCK_SIZE) != ERRCODE_SUCC) {
        sd_deselect();
        sd_clock_idle(1);
        sd_bus_leave();
        osal_printk("[sd] read sector fail sector=%u\r\n", (unsigned)sector);
        return ERRCODE_FAIL;
    }
    sd_deselect();
    sd_clock_idle(1);
    sd_bus_leave();
    return ERRCODE_SUCC;
#else
    (void)sector;
    (void)buf;
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_card_write_sector(uint32_t sector, const uint8_t *buf)
{
#if CONFIG_SD_CARD_ENABLE
    uint8_t resp;
    uint8_t busy;
    uint16_t i;
    uint32_t retry;
    uint32_t arg;

    if (!g_sd_block_ready || buf == NULL || sector >= g_sd_sector_count) {
        osal_printk("[sd] write sector invalid ready=%u sector=%u count=%u buf=%p\r\n",
            g_sd_block_ready ? 1U : 0U, (unsigned)sector, (unsigned)g_sd_sector_count, buf);
        return ERRCODE_FAIL;
    }

    arg = g_sd_is_sdhc ? sector : (sector * SD_BLOCK_SIZE);
    sd_bus_enter();
    sd_select();
    resp = sd_send_cmd_raw(24, arg, 0xFF);
    if (resp != 0x00U) {
        sd_deselect();
        sd_clock_idle(1);
        sd_bus_leave();
        osal_printk("[sd] cmd24 fail sector=%u arg=%u resp=0x%02X\r\n",
            (unsigned)sector, (unsigned)arg, resp);
        return ERRCODE_FAIL;
    }

    (void)sd_spi_byte(0xFF, NULL);
    (void)sd_spi_byte(SD_TOKEN_START_BLOCK, NULL);
    for (i = 0; i < SD_BLOCK_SIZE; i++) {
        if (sd_spi_byte(buf[i], NULL) != ERRCODE_SUCC) {
            sd_deselect();
            sd_clock_idle(1);
            sd_bus_leave();
            return ERRCODE_FAIL;
        }
    }
    (void)sd_spi_byte(0xFF, NULL);
    (void)sd_spi_byte(0xFF, NULL);
    (void)sd_spi_byte(0xFF, &resp);
    if ((resp & 0x1FU) != SD_TOKEN_DATA_ACCEPTED) {
        sd_deselect();
        sd_clock_idle(1);
        sd_bus_leave();
        osal_printk("[sd] write rejected sector=%u token=0x%02X\r\n", (unsigned)sector, resp);
        return ERRCODE_FAIL;
    }

    for (retry = 0; retry < SD_WRITE_BUSY_RETRY_COUNT; retry++) {
        (void)sd_spi_byte(0xFF, &busy);
        if (busy == 0xFFU) {
            break;
        }
    }
    sd_deselect();
    sd_clock_idle(1);
    sd_bus_leave();
    if (retry >= SD_WRITE_BUSY_RETRY_COUNT) {
        osal_printk("[sd] write busy timeout sector=%u\r\n", (unsigned)sector);
        return ERRCODE_FAIL;
    }
    return ERRCODE_SUCC;
#else
    (void)sector;
    (void)buf;
    return ERRCODE_FAIL;
#endif
}

const char *sd_card_status_text(void)
{
    return g_sd_status;
}
