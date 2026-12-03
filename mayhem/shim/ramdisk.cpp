// FatFs disk I/O layer over a RAM buffer. Upstream's FatFS.cpp implements the same callbacks over the
// RP2040 flash (SPIFTL); this is the host equivalent so ff.cpp runs unchanged.
#include <string.h>
#include "ff.h"
#include "diskio.h"
#include "ramdisk.h"

uint8_t *ramdisk_data = nullptr;
size_t ramdisk_size = 0;

namespace fatfs {

static const size_t kSector = 512;

DSTATUS disk_initialize(BYTE pdrv) { return (pdrv == 0 && ramdisk_data) ? 0 : STA_NOINIT; }
DSTATUS disk_status(BYTE pdrv) { return (pdrv == 0 && ramdisk_data) ? 0 : STA_NOINIT; }

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0) return RES_PARERR;
    if ((size_t)sector + count > ramdisk_size / kSector) return RES_PARERR;
    memcpy(buff, ramdisk_data + (size_t)sector * kSector, (size_t)count * kSector);
    return RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0) return RES_PARERR;
    if ((size_t)sector + count > ramdisk_size / kSector) return RES_PARERR;
    memcpy(ramdisk_data + (size_t)sector * kSector, buff, (size_t)count * kSector);
    return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv != 0) return RES_PARERR;
    switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)buff = (LBA_t)(ramdisk_size / kSector); return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buff = (WORD)kSector; return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
    case CTRL_TRIM: return RES_OK;
    default: return RES_PARERR;
    }
}

DWORD get_fattime(void) {
    // 2024-01-01 00:00:00, fixed so results do not depend on the clock.
    return ((DWORD)(2024 - 1980) << 25) | ((DWORD)1 << 21) | ((DWORD)1 << 16);
}
} // namespace fatfs
