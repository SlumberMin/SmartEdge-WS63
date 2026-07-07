#ifndef SD_FATFS_H
#define SD_FATFS_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

errcode_t sd_fatfs_init(void);
errcode_t sd_fatfs_mount(void);
errcode_t sd_fatfs_format(void);
errcode_t sd_fatfs_make_dir(const char *path);
errcode_t sd_fatfs_write_text(const char *path, const char *text);
errcode_t sd_fatfs_append_text(const char *path, const char *text);
errcode_t sd_fatfs_read_file(const char *path, uint8_t *buf, uint32_t buf_size, uint32_t *read_len);
errcode_t sd_fatfs_read_chunk(const char *path, uint32_t offset, uint8_t *buf, uint32_t buf_size, uint32_t *read_len);
errcode_t sd_fatfs_file_size(const char *path, uint32_t *size);
errcode_t sd_fatfs_list_root(char *buf, uint32_t buf_size);
bool sd_fatfs_is_mounted(void);
const char *sd_fatfs_status_text(void);

#ifdef __cplusplus
}
#endif

#endif
