#ifndef P4_FLASH_H
#define P4_FLASH_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define P4_FLASH_SIZE          0x01000000U
#define P4_FLASH_BUFFER_SIZE   4096U

#define P4_FLASH_FACTORY_OFF   0x00010000U
#define P4_FLASH_FACTORY_SIZE  0x00100000U

#define P4_FLASH_KERNEL_OFF    0x00110000U
#define P4_FLASH_KERNEL_SIZE   0x00400000U

#define P4_FLASH_INITRAMFS_OFF  0x00510000U
#define P4_FLASH_INITRAMFS_SIZE 0x00400000U

#define P4_FLASH_DTB_OFF       0x00910000U
#define P4_FLASH_DTB_SIZE      0x00010000U

bool p4_flash_init(void);

bool p4_flash_read(
    uint32_t address,
    void *destination,
    size_t length
);

bool p4_flash_crc32(
    uint32_t address,
    size_t length,
    uint32_t *result
);

bool p4_flash_test(void);

#endif

