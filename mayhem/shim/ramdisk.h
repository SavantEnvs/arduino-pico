#pragma once
#include <stddef.h>
#include <stdint.h>
// RAM block device behind the FatFs disk_* callbacks (512-byte sectors).
extern uint8_t *ramdisk_data;
extern size_t ramdisk_size;
