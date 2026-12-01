#ifndef P4_LINUX_H
#define P4_LINUX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define P4_LINUX_HEADER_SIZE 64U

#define P4_LINUX_MAGIC  UINT64_C(0x0000005643534952)
#define P4_LINUX_MAGIC2 UINT32_C(0x05435352)
#define P4_LINUX_HEADER_VERSION 2U

#define P4_LINUX_RAM_BASE    0x48000000U
#define P4_LINUX_RAM_SIZE    0x02000000U
#define P4_LINUX_KERNEL_SIZE 0x00400000U

typedef struct {
    uint32_t code0;
    uint32_t code1;
    uint64_t text_offset;
    uint64_t image_size;
    uint64_t flags;
    uint32_t version;
    uint32_t res1;
    uint64_t res2;
    uint64_t magic;
    uint32_t magic2;
    uint32_t res3;
} p4_linux_header_t;

_Static_assert(
    sizeof(p4_linux_header_t) == P4_LINUX_HEADER_SIZE,
    "Invalid Linux image header size"
);

_Static_assert(
    offsetof(p4_linux_header_t, magic) == 0x30,
    "Invalid Linux magic offset"
);

_Static_assert(
    offsetof(p4_linux_header_t, magic2) == 0x38,
    "Invalid Linux magic2 offset"
);

bool p4_linux_validate(void);

#endif

