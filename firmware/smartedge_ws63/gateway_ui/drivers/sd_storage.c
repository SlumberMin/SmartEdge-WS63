#include "sd_storage.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "sd_card_probe.h"
#include "soc_osal.h"

#ifndef CONFIG_GATEWAY_SD_STORAGE_ENABLE
#define CONFIG_GATEWAY_SD_STORAGE_ENABLE 0
#endif

#define SD_STORAGE_SECTOR_SIZE       512U
#define SD_STORAGE_MAGIC             0x53454447UL /* "GDES" little-endian marker */
#define SD_STORAGE_VERSION           1U
#define SD_STORAGE_REGION_SECTORS    64U
#define SD_STORAGE_MIN_CARD_SECTORS  128U

#define SD_STORAGE_LOG_SECTORS       24U
#define SD_STORAGE_IR_SECTORS        16U
#define SD_STORAGE_SCENE_SECTORS     8U

#define SD_STORAGE_LOG_OFFSET        1U
#define SD_STORAGE_IR_OFFSET         (SD_STORAGE_LOG_OFFSET + SD_STORAGE_LOG_SECTORS)
#define SD_STORAGE_SCENE_OFFSET      (SD_STORAGE_IR_OFFSET + SD_STORAGE_IR_SECTORS)

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t header_size;
    uint32_t region_base;
    uint32_t region_sectors;
    uint32_t file_len[3];
    uint32_t append_pos[3];
    uint32_t crc;
} sd_storage_header_t;

typedef struct {
    uint32_t offset;
    uint32_t sectors;
} sd_storage_area_t;

static const sd_storage_area_t g_sd_areas[] = {
    [SD_STORAGE_FILE_RUNTIME_LOG] = { SD_STORAGE_LOG_OFFSET, SD_STORAGE_LOG_SECTORS },
    [SD_STORAGE_FILE_IR_SLOTS] = { SD_STORAGE_IR_OFFSET, SD_STORAGE_IR_SECTORS },
    [SD_STORAGE_FILE_SCENE_BACKUP] = { SD_STORAGE_SCENE_OFFSET, SD_STORAGE_SCENE_SECTORS },
};

static char g_sd_storage_status[80] = "SD storage idle";
static bool g_sd_storage_ready = false;
static bool g_sd_selftest_done = false;
static uint32_t g_sd_region_base = 0;
static uint32_t g_sd_selftest_region_base = 0;
static uint32_t g_sd_selftest_card_sectors = 0;
static sd_storage_header_t g_sd_header;
static uint8_t g_sd_sector_buf[SD_STORAGE_SECTOR_SIZE];
static uint8_t g_sd_restore_buf[SD_STORAGE_SECTOR_SIZE];

static const char *sd_storage_file_name(sd_storage_file_t file)
{
    switch (file) {
        case SD_STORAGE_FILE_RUNTIME_LOG:
            return "runtime.log";
        case SD_STORAGE_FILE_IR_SLOTS:
            return "ir_slots.bin";
        case SD_STORAGE_FILE_SCENE_BACKUP:
            return "scene.json";
        default:
            return "unknown";
    }
}

static bool sd_storage_file_valid(sd_storage_file_t file)
{
    return ((uint32_t)file < (sizeof(g_sd_areas) / sizeof(g_sd_areas[0])));
}

static uint32_t sd_storage_file_capacity(sd_storage_file_t file)
{
    return g_sd_areas[file].sectors * SD_STORAGE_SECTOR_SIZE;
}

static uint32_t sd_storage_crc32_simple(const uint8_t *data, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFFUL;
    uint32_t i;
    uint8_t bit;

    for (i = 0; i < len; i++) {
        crc ^= data[i];
        for (bit = 0; bit < 8U; bit++) {
            if ((crc & 1U) != 0U) {
                crc = (crc >> 1) ^ 0xEDB88320UL;
            } else {
                crc >>= 1;
            }
        }
    }
    return ~crc;
}

static uint32_t sd_storage_header_crc(const sd_storage_header_t *header)
{
    sd_storage_header_t tmp = *header;

    tmp.crc = 0;
    return sd_storage_crc32_simple((const uint8_t *)&tmp, sizeof(tmp));
}

static void sd_storage_make_default_header(void)
{
    (void)memset(&g_sd_header, 0, sizeof(g_sd_header));
    g_sd_header.magic = SD_STORAGE_MAGIC;
    g_sd_header.version = SD_STORAGE_VERSION;
    g_sd_header.header_size = (uint16_t)sizeof(g_sd_header);
    g_sd_header.region_base = g_sd_region_base;
    g_sd_header.region_sectors = SD_STORAGE_REGION_SECTORS;
    g_sd_header.crc = sd_storage_header_crc(&g_sd_header);
}

static errcode_t sd_storage_write_header(void)
{
    (void)memset(g_sd_sector_buf, 0xFF, sizeof(g_sd_sector_buf));
    g_sd_header.crc = sd_storage_header_crc(&g_sd_header);
    (void)memcpy(g_sd_sector_buf, &g_sd_header, sizeof(g_sd_header));
    return sd_card_write_sector(g_sd_region_base, g_sd_sector_buf);
}

static errcode_t sd_storage_read_header(void)
{
    if (sd_card_read_sector(g_sd_region_base, g_sd_sector_buf) != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }
    (void)memcpy(&g_sd_header, g_sd_sector_buf, sizeof(g_sd_header));
    if (g_sd_header.magic != SD_STORAGE_MAGIC || g_sd_header.version != SD_STORAGE_VERSION ||
        g_sd_header.region_base != g_sd_region_base || g_sd_header.region_sectors != SD_STORAGE_REGION_SECTORS ||
        g_sd_header.crc != sd_storage_header_crc(&g_sd_header)) {
        osal_printk("[sd_storage] header invalid magic=0x%x ver=%u base=%u crc=0x%x\r\n",
            (unsigned)g_sd_header.magic,
            (unsigned)g_sd_header.version,
            (unsigned)g_sd_header.region_base,
            (unsigned)g_sd_header.crc);
        return ERRCODE_FAIL;
    }
    return ERRCODE_SUCC;
}

static errcode_t sd_storage_format_region(void)
{
    uint32_t sector;

    sd_storage_make_default_header();
    (void)memset(g_sd_sector_buf, 0xFF, sizeof(g_sd_sector_buf));
    for (sector = 1; sector < SD_STORAGE_REGION_SECTORS; sector++) {
        if (sd_card_write_sector(g_sd_region_base + sector, g_sd_sector_buf) != ERRCODE_SUCC) {
            osal_printk("[sd_storage] format fail sector=%u\r\n", (unsigned)(g_sd_region_base + sector));
            return ERRCODE_FAIL;
        }
    }
    return sd_storage_write_header();
}

static errcode_t sd_storage_selftest(void)
{
    uint32_t sector = g_sd_region_base + SD_STORAGE_REGION_SECTORS - 1U;
    uint32_t i;

    if (sd_card_read_sector(sector, g_sd_restore_buf) != ERRCODE_SUCC) {
        osal_printk("[sd_storage] selftest read original fail sector=%u\r\n", (unsigned)sector);
        return ERRCODE_FAIL;
    }

    for (i = 0; i < SD_STORAGE_SECTOR_SIZE; i++) {
        g_sd_sector_buf[i] = (uint8_t)(0xA5U ^ (uint8_t)i ^ (uint8_t)(g_sd_region_base >> (i & 0x03U)));
    }
    if (sd_card_write_sector(sector, g_sd_sector_buf) != ERRCODE_SUCC) {
        osal_printk("[sd_storage] selftest write pattern fail sector=%u\r\n", (unsigned)sector);
        return ERRCODE_FAIL;
    }
    (void)memset(g_sd_sector_buf, 0, sizeof(g_sd_sector_buf));
    if (sd_card_read_sector(sector, g_sd_sector_buf) != ERRCODE_SUCC) {
        (void)sd_card_write_sector(sector, g_sd_restore_buf);
        osal_printk("[sd_storage] selftest readback fail sector=%u\r\n", (unsigned)sector);
        return ERRCODE_FAIL;
    }
    for (i = 0; i < SD_STORAGE_SECTOR_SIZE; i++) {
        uint8_t expected = (uint8_t)(0xA5U ^ (uint8_t)i ^ (uint8_t)(g_sd_region_base >> (i & 0x03U)));
        if (g_sd_sector_buf[i] != expected) {
            (void)sd_card_write_sector(sector, g_sd_restore_buf);
            osal_printk("[sd_storage] selftest mismatch sector=%u off=%u got=0x%02X exp=0x%02X\r\n",
                (unsigned)sector,
                (unsigned)i,
                g_sd_sector_buf[i],
                expected);
            return ERRCODE_FAIL;
        }
    }
    if (sd_card_write_sector(sector, g_sd_restore_buf) != ERRCODE_SUCC) {
        osal_printk("[sd_storage] selftest restore fail sector=%u\r\n", (unsigned)sector);
        return ERRCODE_FAIL;
    }

    osal_printk("[sd_storage] selftest ok sector=%u bytes=%u\r\n",
        (unsigned)sector,
        (unsigned)SD_STORAGE_SECTOR_SIZE);
    return ERRCODE_SUCC;
}

static errcode_t sd_storage_write_linear(sd_storage_file_t file, const uint8_t *data, uint16_t len)
{
    const sd_storage_area_t *area = &g_sd_areas[file];
    uint32_t remain = len;
    uint32_t data_pos = 0;
    uint32_t sector_index = 0;

    while (sector_index < area->sectors) {
        uint32_t copy_len = (remain > SD_STORAGE_SECTOR_SIZE) ? SD_STORAGE_SECTOR_SIZE : remain;

        (void)memset(g_sd_sector_buf, 0xFF, sizeof(g_sd_sector_buf));
        if (copy_len > 0U) {
            (void)memcpy(g_sd_sector_buf, &data[data_pos], copy_len);
        }
        if (sd_card_write_sector(g_sd_region_base + area->offset + sector_index, g_sd_sector_buf) != ERRCODE_SUCC) {
            return ERRCODE_FAIL;
        }
        if (remain <= SD_STORAGE_SECTOR_SIZE) {
            break;
        }
        remain -= SD_STORAGE_SECTOR_SIZE;
        data_pos += SD_STORAGE_SECTOR_SIZE;
        sector_index++;
    }

    g_sd_header.file_len[file] = len;
    g_sd_header.append_pos[file] = len;
    return sd_storage_write_header();
}

static errcode_t sd_storage_write_bytes_at(sd_storage_file_t file, uint32_t offset, const uint8_t *data, uint16_t len)
{
    const sd_storage_area_t *area = &g_sd_areas[file];
    uint32_t capacity = sd_storage_file_capacity(file);
    uint32_t written = 0;

    while (written < len) {
        uint32_t absolute = (offset + written) % capacity;
        uint32_t sector_in_file = absolute / SD_STORAGE_SECTOR_SIZE;
        uint32_t in_sector = absolute % SD_STORAGE_SECTOR_SIZE;
        uint32_t chunk = SD_STORAGE_SECTOR_SIZE - in_sector;

        if (chunk > ((uint32_t)len - written)) {
            chunk = (uint32_t)len - written;
        }
        if (sd_card_read_sector(g_sd_region_base + area->offset + sector_in_file, g_sd_sector_buf) != ERRCODE_SUCC) {
            (void)memset(g_sd_sector_buf, 0xFF, sizeof(g_sd_sector_buf));
        }
        (void)memcpy(&g_sd_sector_buf[in_sector], &data[written], chunk);
        if (sd_card_write_sector(g_sd_region_base + area->offset + sector_in_file, g_sd_sector_buf) != ERRCODE_SUCC) {
            return ERRCODE_FAIL;
        }
        written += chunk;
    }
    return ERRCODE_SUCC;
}

errcode_t sd_storage_init(void)
{
#if CONFIG_GATEWAY_SD_STORAGE_ENABLE
    uint32_t sectors;
    uint32_t region_base;

    osal_printk("[sd_storage] init begin card_present=%u card_ready=%u block_ready=%u probe=\"%s\"\r\n",
        sd_card_is_present() ? 1U : 0U,
        sd_card_is_ready() ? 1U : 0U,
        sd_card_block_ready() ? 1U : 0U,
        sd_card_status_text());
    if (!sd_card_block_ready()) {
        g_sd_storage_ready = false;
        g_sd_selftest_done = false;
        (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD storage: block not ready");
        osal_printk("[sd_storage] init fail: block device not ready, status=\"%s\"\r\n",
            sd_card_status_text());
        return ERRCODE_FAIL;
    }

    sectors = sd_card_sector_count();
    if (sectors < (SD_STORAGE_MIN_CARD_SECTORS + SD_STORAGE_REGION_SECTORS)) {
        g_sd_storage_ready = false;
        g_sd_selftest_done = false;
        (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD storage: card too small");
        osal_printk("[sd_storage] init fail: card too small sectors=%u\r\n", (unsigned)sectors);
        return ERRCODE_FAIL;
    }
    region_base = sectors - SD_STORAGE_REGION_SECTORS;
    if (g_sd_storage_ready && g_sd_region_base == region_base) {
        (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD storage ready @%u",
            (unsigned)g_sd_region_base);
        osal_printk("[sd_storage] already ready base=%u sectors=%u, skip selftest\r\n",
            (unsigned)g_sd_region_base,
            (unsigned)sectors);
        return ERRCODE_SUCC;
    }

    g_sd_storage_ready = false;
    g_sd_region_base = region_base;

    if (sd_storage_read_header() != ERRCODE_SUCC) {
        osal_printk("[sd_storage] creating SmartEdge raw region base=%u sectors=%u\r\n",
            (unsigned)g_sd_region_base,
            (unsigned)SD_STORAGE_REGION_SECTORS);
        if (sd_storage_format_region() != ERRCODE_SUCC) {
            (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD storage: format fail");
            return ERRCODE_FAIL;
        }
    }
    if (!g_sd_selftest_done || g_sd_selftest_region_base != g_sd_region_base ||
        g_sd_selftest_card_sectors != sectors) {
        if (sd_storage_selftest() != ERRCODE_SUCC) {
            g_sd_selftest_done = false;
            (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD storage: selftest fail");
            return ERRCODE_FAIL;
        }
        g_sd_selftest_done = true;
        g_sd_selftest_region_base = g_sd_region_base;
        g_sd_selftest_card_sectors = sectors;
    } else {
        osal_printk("[sd_storage] selftest already passed base=%u sectors=%u\r\n",
            (unsigned)g_sd_region_base,
            (unsigned)sectors);
    }

    g_sd_storage_ready = true;
    (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD storage ready @%u",
        (unsigned)g_sd_region_base);
    osal_printk("[sd_storage] ready base=%u size=%uKB log=%u ir=%u scene=%u\r\n",
        (unsigned)g_sd_region_base,
        (unsigned)(SD_STORAGE_REGION_SECTORS / 2U),
        (unsigned)g_sd_header.file_len[SD_STORAGE_FILE_RUNTIME_LOG],
        (unsigned)g_sd_header.file_len[SD_STORAGE_FILE_IR_SLOTS],
        (unsigned)g_sd_header.file_len[SD_STORAGE_FILE_SCENE_BACKUP]);
    return ERRCODE_SUCC;
#else
    (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD storage disabled");
    osal_printk("[sd_storage] init skipped: CONFIG_GATEWAY_SD_STORAGE_ENABLE=0\r\n");
    return ERRCODE_FAIL;
#endif
}

errcode_t sd_storage_read(sd_storage_file_t file, uint8_t *buf, uint16_t buf_size, uint16_t *read_len)
{
    const sd_storage_area_t *area;
    uint32_t len;
    uint32_t copied = 0;

    if (read_len != NULL) {
        *read_len = 0;
    }
    if (!g_sd_storage_ready || !sd_storage_file_valid(file) || buf == NULL || buf_size == 0U) {
        (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD read: not ready");
        return ERRCODE_FAIL;
    }

    area = &g_sd_areas[file];
    len = g_sd_header.file_len[file];
    if (len > buf_size) {
        len = buf_size;
    }

    while (copied < len) {
        uint32_t chunk = len - copied;

        if (chunk > SD_STORAGE_SECTOR_SIZE) {
            chunk = SD_STORAGE_SECTOR_SIZE;
        }
        if (sd_card_read_sector(g_sd_region_base + area->offset + (copied / SD_STORAGE_SECTOR_SIZE),
            g_sd_sector_buf) != ERRCODE_SUCC) {
            (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD read %s fail",
                sd_storage_file_name(file));
            return ERRCODE_FAIL;
        }
        (void)memcpy(&buf[copied], g_sd_sector_buf, chunk);
        copied += chunk;
    }

    if (read_len != NULL) {
        *read_len = (uint16_t)copied;
    }
    (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD read %s %uB",
        sd_storage_file_name(file),
        (unsigned)copied);
    osal_printk("[sd_storage] read %s len=%u\r\n", sd_storage_file_name(file), (unsigned)copied);
    return ERRCODE_SUCC;
}

errcode_t sd_storage_write(sd_storage_file_t file, const uint8_t *data, uint16_t len)
{
    uint32_t capacity;

    if (!g_sd_storage_ready || !sd_storage_file_valid(file) || data == NULL) {
        (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD write: not ready");
        return ERRCODE_FAIL;
    }
    capacity = sd_storage_file_capacity(file);
    if (len > capacity) {
        osal_printk("[sd_storage] write %s truncate len=%u cap=%u\r\n",
            sd_storage_file_name(file),
            (unsigned)len,
            (unsigned)capacity);
        len = (uint16_t)capacity;
    }

    if (sd_storage_write_linear(file, data, len) != ERRCODE_SUCC) {
        (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD write %s fail",
            sd_storage_file_name(file));
        return ERRCODE_FAIL;
    }

    (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD write %s %uB",
        sd_storage_file_name(file),
        (unsigned)len);
    osal_printk("[sd_storage] write %s len=%u\r\n", sd_storage_file_name(file), (unsigned)len);
    return ERRCODE_SUCC;
}

errcode_t sd_storage_append(sd_storage_file_t file, const uint8_t *data, uint16_t len)
{
    uint32_t capacity;
    uint32_t pos;

    if (!g_sd_storage_ready || !sd_storage_file_valid(file) || data == NULL || len == 0U) {
        (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD append: not ready");
        return ERRCODE_FAIL;
    }

    capacity = sd_storage_file_capacity(file);
    if (len > capacity) {
        data = &data[len - capacity];
        len = (uint16_t)capacity;
    }
    pos = g_sd_header.append_pos[file] % capacity;
    if (sd_storage_write_bytes_at(file, pos, data, len) != ERRCODE_SUCC) {
        (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD append %s fail",
            sd_storage_file_name(file));
        return ERRCODE_FAIL;
    }

    g_sd_header.append_pos[file] = (pos + len) % capacity;
    if (g_sd_header.file_len[file] < capacity) {
        uint32_t new_len = g_sd_header.file_len[file] + len;
        g_sd_header.file_len[file] = (new_len > capacity) ? capacity : new_len;
    }
    if (sd_storage_write_header() != ERRCODE_SUCC) {
        return ERRCODE_FAIL;
    }

    (void)snprintf(g_sd_storage_status, sizeof(g_sd_storage_status), "SD append %s %uB",
        sd_storage_file_name(file),
        (unsigned)len);
    osal_printk("[sd_storage] append %s len=%u pos=%u file_len=%u\r\n",
        sd_storage_file_name(file),
        (unsigned)len,
        (unsigned)pos,
        (unsigned)g_sd_header.file_len[file]);
    return ERRCODE_SUCC;
}

bool sd_storage_is_available(void)
{
#if CONFIG_GATEWAY_SD_STORAGE_ENABLE
    return g_sd_storage_ready;
#else
    return false;
#endif
}

const char *sd_storage_status_text(void)
{
    return g_sd_storage_status;
}
