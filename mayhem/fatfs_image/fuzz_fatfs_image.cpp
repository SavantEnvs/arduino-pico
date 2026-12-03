// Fuzz the FatFs volume parser (libraries/FatFS/src/ff.cpp, upstream config ffconf.h) with an
// untrusted FAT image: the flash volume FatFSUSB exports over USB mass storage can be rewritten by
// the host, and FatFS.begin() then mounts whatever is there. The input is the disk image (512-byte
// sectors); the harness mounts it and walks it through the public f_* API: volume info, directory
// tree, file reads, then a few writes (create, append, mkdir, rename, unlink) that exercise the FAT
// allocation code on the attacker's tables. The image is copied, so each run starts from the input.
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "ff.h"
#include "ramdisk.h"

using namespace fatfs;

static void walk(const char *path, int depth) {
    DIR dir;
    FILINFO fno;
    if (f_opendir(&dir, path) != FR_OK) return;
    for (int n = 0; n < 64; n++) {
        if (f_readdir(&dir, &fno) != FR_OK || fno.fname[0] == 0) break;
        char sub[300];
        snprintf(sub, sizeof(sub), "%s/%s", path, fno.fname);
        if (fno.fattrib & AM_DIR) {
            if (depth < 4) walk(sub, depth + 1);
        } else {
            FIL fp;
            if (f_open(&fp, sub, FA_READ) == FR_OK) {
                static BYTE buf[4096];
                UINT br;
                for (int i = 0; i < 16; i++) {
                    if (f_read(&fp, buf, sizeof(buf), &br) != FR_OK || br == 0) break;
                }
                f_lseek(&fp, f_size(&fp) / 2);
                f_read(&fp, buf, 16, &br);
                f_close(&fp);
            }
            FILINFO st;
            f_stat(sub, &st);
        }
    }
    f_closedir(&dir);
    f_findfirst(&dir, &fno, path, "*.TXT");
    f_closedir(&dir);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    // The disk is whole 512-byte sectors; keep it small enough to copy per input.
    if (size < 512 || size > (1u << 20)) return -1;
    size_t disk = size & ~(size_t)511;
    ramdisk_data = (uint8_t *)malloc(disk);
    memcpy(ramdisk_data, data, disk);
    ramdisk_size = disk;

    FATFS fs;
    if (f_mount(&fs, "", 1) == FR_OK) {
        DWORD nclst;
        FATFS *pfs;
        f_getfree("", &nclst, &pfs);
        char label[34];
        DWORD vsn;
        f_getlabel("", label, &vsn);
        walk("", 0);

        FIL fp;
        UINT bw;
        if (f_open(&fp, "/FUZZ.TXT", FA_WRITE | FA_OPEN_APPEND) == FR_OK) {
            static const char msg[] = "fuzz data written by the harness";
            f_write(&fp, msg, sizeof(msg), &bw);
            f_sync(&fp);
            f_truncate(&fp);
            f_close(&fp);
        }
        f_mkdir("/NEWDIR");
        f_rename("/FUZZ.TXT", "/NEWDIR/MOVED.TXT");
        f_unlink("/NEWDIR/MOVED.TXT");
        f_unlink("/NEWDIR");
        f_setlabel("FUZZVOL");
    }
    // f_mount registers &fs even when mounting fails; always unregister it before fs goes out of
    // scope so the next input starts with no volume.
    f_mount(nullptr, "", 0);
    free(ramdisk_data);
    ramdisk_data = nullptr;
    ramdisk_size = 0;
    return 0;
}
