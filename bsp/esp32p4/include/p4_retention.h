#ifndef P4_RETENTION_H
#define P4_RETENTION_H

#include <stdint.h>
#include <stdbool.h>

#define P4_RETENTION_MAGIC       0x50345254U
#define P4_RETENTION_VERSION     1U
#define P4_RETENTION_SIZE        8192U
#define P4_RETENTION_HEADER_SIZE 64U
#define P4_RETENTION_ALIGNMENT   128U

#define P4_RETENTION_WORDS \
    ((P4_RETENTION_SIZE - P4_RETENTION_HEADER_SIZE) / 4U)

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t size;
    uint32_t generation;
    uint32_t payload_crc;
    uint32_t header_crc;
    uint32_t reserved[10];
} p4_retention_header_t;

typedef struct {
    p4_retention_header_t header;
    uint32_t payload[P4_RETENTION_WORDS];
} p4_retention_block_t;

_Static_assert(
    sizeof(p4_retention_header_t) == 64,
    "Invalid retention header size"
);

_Static_assert(
    sizeof(p4_retention_block_t) == 8192,
    "Invalid retention block size"
);

void p4_retention_test(void)
    __attribute__((noreturn));

#endif
