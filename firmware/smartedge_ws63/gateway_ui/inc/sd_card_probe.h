#ifndef SD_CARD_PROBE_H
#define SD_CARD_PROBE_H

#include <stdbool.h>
#include <stdint.h>
#include "errcode.h"

#ifdef __cplusplus
extern "C" {
#endif

errcode_t sd_card_probe_init(void);
errcode_t sd_card_probe_once(void);
bool sd_card_is_present(void);
bool sd_card_is_ready(void);
bool sd_card_block_ready(void);
uint32_t sd_card_sector_count(void);
errcode_t sd_card_read_sector(uint32_t sector, uint8_t *buf);
errcode_t sd_card_write_sector(uint32_t sector, const uint8_t *buf);
const char *sd_card_status_text(void);

#ifdef __cplusplus
}
#endif

#endif
