#ifndef P4_IMAGE_H
#define P4_IMAGE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define P4_IMAGE_MAGIC        0x4D493450U
#define P4_IMAGE_VERSION      1U
#define P4_IMAGE_HEADER_SIZE  64U

#define P4_IMAGE_KERNEL       1U
#define P4_IMAGE_INITRAMFS    2U
#define P4_IMAGE_DTB          3U

#define P4_KERNEL_LOAD_ADDR    0x48000000U
#define P4_INITRAMFS_LOAD_ADDR 0x48400000U
#define P4_DTB_LOAD_ADDR       0x48800000U

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t type;
    uint32_t header_size;
    uint32_t payload_size;
    uint32_t load_address;
    uint32_t payload_crc32;
    uint32_t header_crc32;
    uint32_t flags;
    uint32_t reserved[7];
} p4_image_header_t;

typedef struct {
    uint32_t flash_offset;
    uint32_t capacity;
    uint32_t type;
    uint32_t load_address;
    const char *name;
} p4_image_partition_t;

_Static_assert(
    sizeof(p4_image_header_t) == P4_IMAGE_HEADER_SIZE,
    "Invalid P4IMG header size"
);

_Static_assert(
    offsetof(p4_image_header_t, header_crc32) == 0x1C,
    "Invalid header CRC32 offset"
);

_Static_assert(
    offsetof(p4_image_header_t, reserved) == 0x24,
    "Invalid reserved fields offset"
);

extern const p4_image_partition_t p4_image_partitions[3];

bool p4_image_read_header(
    const p4_image_partition_t *partition,
    p4_image_header_t *header
);

bool p4_image_validate(
    const p4_image_partition_t *partition,
    p4_image_header_t *header
);

bool p4_image_test(void);

bool p4_image_load(
    const p4_image_partition_t *partition,
    p4_image_header_t *header
);

bool p4_image_load_all(void);

#endif

