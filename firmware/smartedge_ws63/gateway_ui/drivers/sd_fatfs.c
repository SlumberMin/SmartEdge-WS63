#include "sd_fatfs.h"

#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "sd_card_probe.h"
#include "soc_osal.h"

#ifndef CONFIG_GATEWAY_SD_FATFS_ENABLE
#define CONFIG_GATEWAY_SD_FATFS_ENABLE 0
#endif

#define SD_FATFS_RETRY_COOLDOWN_MS 3000U

static FATFS g_sd_fatfs;
static bool g_sd_fatfs_mounted = false;
static char g_sd_fatfs_status[96] = "FatFs idle";
static uint32_t g_sd_fatfs_next_retry_ms = 0;

static uint32_t sd_fatfs_now_ms(void)
{
    return osal_jiffies_to_msecs(osal_get_jiffies());
}

static bool sd_fatfs_retry_allowed(void)
{
    uint32_t now = sd_fatfs_now_ms();

    return g_sd_fatfs_next_retry_ms == 0U || (int32_t)(now - g_sd_fatfs_next_retry_ms) >= 0;
}

static void sd_fatfs_set_retry_cooldown(void)
{
    g_sd_fatfs_next_retry_ms = sd_fatfs_now_ms() + SD_FATFS_RETRY_COOLDOWN_MS;
}

errcode_t sd_fatfs_mount(void)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    FRESULT fr;

    if (!g_sd_fatfs_mounted && !sd_card_block_ready() && !sd_fatfs_retry_allowed()) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs: retry cooldown");
        return ERRCODE_FAIL;
    }

    if (!sd_card_block_ready()) {
        (void)sd_card_probe_once();
    }
    if (!sd_card_block_ready()) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs: SD block not ready");
        osal_printk("[sd_fatfs] mount fail: block not ready status=\"%s\"\r\n", sd_card_status_text());
        g_sd_fatfs_mounted = false;
        sd_fatfs_set_retry_cooldown();
        return ERRCODE_FAIL;
    }

    fr = f_mount(&g_sd_fatfs, "0:", 1);
    if (fr != FR_OK) {
        g_sd_fatfs_mounted = false;
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs mount fail %u", (unsigned)fr);
        osal_printk("[sd_fatfs] mount fail fr=%u card=\"%s\"\r\n", (unsigned)fr, sd_card_status_text());
        sd_fatfs_set_retry_cooldown();
        return ERRCODE_FAIL;
    }

    g_sd_fatfs_mounted = true;
    g_sd_fatfs_next_retry_ms = 0;
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs mounted %luMB",
        (unsigned long)(sd_card_sector_count() / 2048U));
    osal_printk("[sd_fatfs] mounted sectors=%lu status=\"%s\"\r\n",
        (unsigned long)sd_card_sector_count(), g_sd_fatfs_status);
    return ERRCODE_SUCC;
#else
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs disabled");
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_fatfs_init(void)
{
    return sd_fatfs_mount();
}

errcode_t sd_fatfs_format(void)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    static uint8_t work[4096];
    MKFS_PARM opt = {FM_ANY, 0, 0, 0, 0};
    FRESULT fr;

    if (!sd_card_block_ready()) {
        (void)sd_card_probe_once();
    }
    if (!sd_card_block_ready()) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs format: SD not ready");
        return ERRCODE_FAIL;
    }

    (void)f_mount(NULL, "0:", 0);
    g_sd_fatfs_mounted = false;
    fr = f_mkfs("0:", &opt, work, sizeof(work));
    if (fr != FR_OK) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs format fail %u", (unsigned)fr);
        osal_printk("[sd_fatfs] format fail fr=%u\r\n", (unsigned)fr);
        return ERRCODE_FAIL;
    }
    return sd_fatfs_mount();
#else
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs disabled");
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_fatfs_make_dir(const char *path)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    FRESULT fr;

    if (path == NULL) {
        return ERRCODE_FAIL;
    }
    if (!g_sd_fatfs_mounted && sd_fatfs_mount() != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    fr = f_mkdir(path);
    if (fr != FR_OK && fr != FR_EXIST) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs mkdir %s fail %u", path, (unsigned)fr);
        return ERRCODE_FAIL;
    }
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs mkdir ok");
    return ERRCODE_SUCC;
#else
    (void)path;
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_fatfs_write_text(const char *path, const char *text)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    FIL file;
    FRESULT fr;
    UINT written = 0;
    uint32_t len;

    if (path == NULL || text == NULL) {
        return ERRCODE_FAIL;
    }
    if (!g_sd_fatfs_mounted && sd_fatfs_mount() != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    len = (uint32_t)strlen(text);
    fr = f_open(&file, path, FA_CREATE_ALWAYS | FA_WRITE);
    if (fr != FR_OK) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs open %s fail %u", path, (unsigned)fr);
        return ERRCODE_FAIL;
    }
    fr = f_write(&file, text, (UINT)len, &written);
    (void)f_close(&file);
    if (fr != FR_OK || written != len) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs write fail %u", (unsigned)fr);
        return ERRCODE_FAIL;
    }
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs wrote %luB", (unsigned long)written);
    return ERRCODE_SUCC;
#else
    (void)path;
    (void)text;
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_fatfs_append_text(const char *path, const char *text)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    FIL file;
    FRESULT fr;
    UINT written = 0;
    uint32_t len;

    if (path == NULL || text == NULL) {
        return ERRCODE_FAIL;
    }
    if (!g_sd_fatfs_mounted && sd_fatfs_mount() != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    len = (uint32_t)strlen(text);
    fr = f_open(&file, path, FA_OPEN_APPEND | FA_WRITE);
    if (fr != FR_OK) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs append open fail %u", (unsigned)fr);
        return ERRCODE_FAIL;
    }
    fr = f_write(&file, text, (UINT)len, &written);
    (void)f_close(&file);
    if (fr != FR_OK || written != len) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs append fail %u", (unsigned)fr);
        return ERRCODE_FAIL;
    }
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs appended %luB", (unsigned long)written);
    return ERRCODE_SUCC;
#else
    (void)path;
    (void)text;
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_fatfs_read_file(const char *path, uint8_t *buf, uint32_t buf_size, uint32_t *read_len)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    FIL file;
    FRESULT fr;
    UINT got = 0;

    if (read_len != NULL) {
        *read_len = 0;
    }
    if (path == NULL || buf == NULL || buf_size == 0U) {
        return ERRCODE_FAIL;
    }
    if (!g_sd_fatfs_mounted && sd_fatfs_mount() != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    fr = f_open(&file, path, FA_READ);
    if (fr != FR_OK) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs open %s fail %u", path, (unsigned)fr);
        return ERRCODE_FAIL;
    }
    fr = f_read(&file, buf, (UINT)buf_size, &got);
    (void)f_close(&file);
    if (fr != FR_OK) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs read fail %u", (unsigned)fr);
        return ERRCODE_FAIL;
    }
    if (read_len != NULL) {
        *read_len = (uint32_t)got;
    }
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs read %luB", (unsigned long)got);
    return ERRCODE_SUCC;
#else
    (void)path;
    (void)buf;
    (void)buf_size;
    (void)read_len;
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_fatfs_read_chunk(const char *path, uint32_t offset, uint8_t *buf, uint32_t buf_size, uint32_t *read_len)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    FIL file;
    FRESULT fr;
    UINT got = 0;

    if (read_len != NULL) {
        *read_len = 0;
    }
    if (path == NULL || buf == NULL || buf_size == 0U) {
        return ERRCODE_FAIL;
    }
    if (!g_sd_fatfs_mounted && sd_fatfs_mount() != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    fr = f_open(&file, path, FA_READ);
    if (fr == FR_OK) {
        fr = f_lseek(&file, (FSIZE_t)offset);
    }
    if (fr == FR_OK) {
        fr = f_read(&file, buf, (UINT)buf_size, &got);
    }
    (void)f_close(&file);
    if (fr != FR_OK) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs chunk read fail %u", (unsigned)fr);
        return ERRCODE_FAIL;
    }
    if (read_len != NULL) {
        *read_len = (uint32_t)got;
    }
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs chunk %luB", (unsigned long)got);
    return ERRCODE_SUCC;
#else
    (void)path;
    (void)offset;
    (void)buf;
    (void)buf_size;
    (void)read_len;
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_fatfs_file_size(const char *path, uint32_t *size)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    FILINFO info;
    FRESULT fr;

    if (size != NULL) {
        *size = 0;
    }
    if (path == NULL || size == NULL) {
        return ERRCODE_FAIL;
    }
    if (!g_sd_fatfs_mounted && sd_fatfs_mount() != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }
    fr = f_stat(path, &info);
    if (fr != FR_OK) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs stat fail %u", (unsigned)fr);
        return ERRCODE_FAIL;
    }
    *size = (uint32_t)info.fsize;
    return ERRCODE_SUCC;
#else
    (void)path;
    (void)size;
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_fatfs_list_root(char *buf, uint32_t buf_size)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    DIR dir;
    FILINFO info;
    FRESULT fr;
    uint32_t used = 0;

    if (buf == NULL || buf_size == 0U) {
        return ERRCODE_FAIL;
    }
    buf[0] = '\0';
    if (!g_sd_fatfs_mounted && sd_fatfs_mount() != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }
    fr = f_opendir(&dir, "0:/");
    if (fr != FR_OK) {
        (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs list fail %u", (unsigned)fr);
        return ERRCODE_FAIL;
    }
    while (f_readdir(&dir, &info) == FR_OK && info.fname[0] != '\0') {
        int n = snprintf(&buf[used], (used < buf_size) ? (buf_size - used) : 0U,
            "%s%s%luB\n",
            ((info.fattrib & AM_DIR) != 0U) ? "[D] " : "[F] ",
            info.fname,
            (unsigned long)info.fsize);
        if (n <= 0) {
            break;
        }
        used += (uint32_t)n;
        if (used >= buf_size) {
            buf[buf_size - 1U] = '\0';
            break;
        }
    }
    (void)f_closedir(&dir);
    (void)snprintf(g_sd_fatfs_status, sizeof(g_sd_fatfs_status), "FatFs list ok");
    return ERRCODE_SUCC;
#else
    (void)buf;
    (void)buf_size;
    return ERRCODE_FAIL;
#endif
}

bool sd_fatfs_is_mounted(void)
{
#if CONFIG_GATEWAY_SD_FATFS_ENABLE
    return g_sd_fatfs_mounted;
#else
    return false;
#endif
}

const char *sd_fatfs_status_text(void)
{
    return g_sd_fatfs_status;
}
