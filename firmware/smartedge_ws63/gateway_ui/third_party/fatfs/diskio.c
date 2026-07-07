#include "ff.h"
#include "diskio.h"

#include <stddef.h>

#include "sd_card_probe.h"

#define FATFS_SD_PDRV 0

DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv != FATFS_SD_PDRV) {
        return STA_NOINIT;
    }
    if (!sd_card_block_ready()) {
        (void)sd_card_probe_once();
    }
    return sd_card_block_ready() ? 0 : STA_NOINIT;
}

DSTATUS disk_status(BYTE pdrv)
{
    if (pdrv != FATFS_SD_PDRV) {
        return STA_NOINIT;
    }
    return sd_card_block_ready() ? 0 : STA_NOINIT;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    UINT i;

    if (pdrv != FATFS_SD_PDRV || buff == NULL || count == 0U || !sd_card_block_ready()) {
        return RES_PARERR;
    }
    for (i = 0; i < count; i++) {
        if (sd_card_read_sector((uint32_t)(sector + i), &buff[i * 512U]) != ERRCODE_SUCC) {
            return RES_ERROR;
        }
    }
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    UINT i;

    if (pdrv != FATFS_SD_PDRV || buff == NULL || count == 0U || !sd_card_block_ready()) {
        return RES_PARERR;
    }
    for (i = 0; i < count; i++) {
        if (sd_card_write_sector((uint32_t)(sector + i), &buff[i * 512U]) != ERRCODE_SUCC) {
            return RES_ERROR;
        }
    }
    return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    if (pdrv != FATFS_SD_PDRV) {
        return RES_PARERR;
    }
    switch (cmd) {
        case CTRL_SYNC:
            return RES_OK;
        case GET_SECTOR_COUNT:
            if (buff == NULL) {
                return RES_PARERR;
            }
            *(LBA_t *)buff = (LBA_t)sd_card_sector_count();
            return RES_OK;
        case GET_SECTOR_SIZE:
            if (buff == NULL) {
                return RES_PARERR;
            }
            *(WORD *)buff = 512U;
            return RES_OK;
        case GET_BLOCK_SIZE:
            if (buff == NULL) {
                return RES_PARERR;
            }
            *(DWORD *)buff = 1U;
            return RES_OK;
        default:
            return RES_PARERR;
    }
}
