#ifndef P4_PMP_H
#define P4_PMP_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define P4_PMP_ENTRY_COUNT       16U
#define P4_PMP_GRANULARITY      128U

#define P4_PMP_R                0x01U
#define P4_PMP_W                0x02U
#define P4_PMP_X                0x04U

#define P4_PMP_OFF              0x00U
#define P4_PMP_TOR              0x08U
#define P4_PMP_NA4              0x10U
#define P4_PMP_NAPOT            0x18U
#define P4_PMP_A_MASK           0x18U
#define P4_PMP_L                0x80U

#define P4_PMP_USER_CODE_ENTRY  9U
#define P4_PMP_USER_DATA_ENTRY  10U

#define P4_PMP_USER_REGION_SIZE (64U * 1024U)

typedef struct {
    uint32_t address;
    uint8_t config;
} p4_pmp_entry_t;

bool p4_pmp_read_entry(
    unsigned int entry,
    p4_pmp_entry_t *result);

bool p4_pmp_encode_napot(
    uintptr_t base,
    size_t size,
    uint32_t *encoded);

bool p4_pmp_configure_user(
    uintptr_t code_base,
    uintptr_t data_base);

void p4_pmp_dump(void);
void p4_pmp_test(void);

#endif

