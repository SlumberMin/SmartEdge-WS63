#ifndef SD_STORAGE_H
#define SD_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SD_STORAGE_FILE_RUNTIME_LOG = 0,
    SD_STORAGE_FILE_IR_SLOTS,
    SD_STORAGE_FILE_SCENE_BACKUP,
} sd_storage_file_t;

errcode_t sd_storage_init(void);
errcode_t sd_storage_read(sd_storage_file_t file, uint8_t *buf, uint16_t buf_size, uint16_t *read_len);
errcode_t sd_storage_write(sd_storage_file_t file, const uint8_t *data, uint16_t len);
errcode_t sd_storage_append(sd_storage_file_t file, const uint8_t *data, uint16_t len);
bool sd_storage_is_available(void);
const char *sd_storage_status_text(void);

#ifdef __cplusplus
}
#endif

#endif
