#include "p4_pmp.h"

#include "esp_attr.h"
#include "esp_rom_sys.h"

#define READ_CSR(csr)                         \
    ({                                        \
        uint32_t value;                       \
        __asm__ volatile (                    \
            "csrr %0, " #csr                  \
            : "=r"(value));                   \
        value;                                \
    })

#define WRITE_CSR(csr, value)                 \
    __asm__ volatile (                        \
        "csrw " #csr ", %0"                   \
        :                                     \
        : "r"((uint32_t)(value))              \
        : "memory")

static IRAM_ATTR __attribute__((noreturn))
void p4_pmp_fatal(const char *reason)
{
    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    esp_rom_printf("[PMP] ERROR: %s\n", reason);
    esp_rom_printf("[PMP] FAILED\n");

    for (;;) {
        __asm__ volatile ("wfi");
    }
}

static uint32_t IRAM_ATTR
p4_pmp_read_config(unsigned int index)
{
    switch (index) {
    case 0:
        return READ_CSR(pmpcfg0);
    case 1:
        return READ_CSR(pmpcfg1);
    case 2:
        return READ_CSR(pmpcfg2);
    case 3:
        return READ_CSR(pmpcfg3);
    default:
        return 0;
    }
}

static uint32_t IRAM_ATTR
p4_pmp_read_address(unsigned int entry)
{
    switch (entry) {
    case 0:  return READ_CSR(pmpaddr0);
    case 1:  return READ_CSR(pmpaddr1);
    case 2:  return READ_CSR(pmpaddr2);
    case 3:  return READ_CSR(pmpaddr3);
    case 4:  return READ_CSR(pmpaddr4);
    case 5:  return READ_CSR(pmpaddr5);
    case 6:  return READ_CSR(pmpaddr6);
    case 7:  return READ_CSR(pmpaddr7);
    case 8:  return READ_CSR(pmpaddr8);
    case 9:  return READ_CSR(pmpaddr9);
    case 10: return READ_CSR(pmpaddr10);
    case 11: return READ_CSR(pmpaddr11);
    case 12: return READ_CSR(pmpaddr12);
    case 13: return READ_CSR(pmpaddr13);
    case 14: return READ_CSR(pmpaddr14);
    case 15: return READ_CSR(pmpaddr15);
    default: return 0;
    }
}

bool IRAM_ATTR p4_pmp_read_entry(
    unsigned int entry,
    p4_pmp_entry_t *result)
{
    uint32_t config;
    unsigned int shift;

    if (entry >= P4_PMP_ENTRY_COUNT || !result)
        return false;

    config = p4_pmp_read_config(entry / 4U);
    shift = (entry % 4U) * 8U;

    result->address = p4_pmp_read_address(entry);
    result->config = (uint8_t)(config >> shift);

    return true;
}

bool IRAM_ATTR p4_pmp_encode_napot(
    uintptr_t base,
    size_t size,
    uint32_t *encoded)
{
    if (!encoded)
        return false;

    if (size < P4_PMP_GRANULARITY)
        return false;

    /* Size must be a power of two */
    if ((size & (size - 1U)) != 0)
        return false;

    /* Base must be naturally aligned */
    if ((base & (size - 1U)) != 0)
        return false;

    if ((size - 1U) > UINTPTR_MAX - base)
        return false;

    *encoded = (uint32_t)(
        (base >> 2U) |
        ((size >> 3U) - 1U)
    );

    return true;
}

void IRAM_ATTR p4_pmp_dump(void)
{
    p4_pmp_entry_t entry;

    esp_rom_printf("\n[PMP] Entry table\n");

    for (unsigned int i = 0;
         i < P4_PMP_ENTRY_COUNT;
         i++) {

        if (!p4_pmp_read_entry(i, &entry))
            p4_pmp_fatal("Cannot read PMP entry");

        esp_rom_printf(
            "  PMP%02u addr=0x%08x cfg=0x%02x "
            "%c%c%c %s\n",
            i,
            entry.address,
            (unsigned int)entry.config,
            (entry.config & P4_PMP_R) ? 'R' : '-',
            (entry.config & P4_PMP_W) ? 'W' : '-',
            (entry.config & P4_PMP_X) ? 'X' : '-',
            (entry.config & P4_PMP_L) ?
                "LOCKED" : "UNLOCKED"
        );
    }
}

bool IRAM_ATTR p4_pmp_configure_user(
    uintptr_t code_base,
    uintptr_t data_base)
{
    uint32_t code_address;
    uint32_t data_address;
    uint32_t old_config;
    uint32_t new_config;
    uint32_t old_address9;
    uint32_t old_address10;

    p4_pmp_entry_t code;
    p4_pmp_entry_t data;
    p4_pmp_entry_t next;

    /* This function requires MIE disabled */
    if (READ_CSR(mstatus) & 8U)
        return false;

    if (code_base == data_base)
        return false;

    if (!p4_pmp_encode_napot(
            code_base,
            P4_PMP_USER_REGION_SIZE,
            &code_address))
        return false;

    if (!p4_pmp_encode_napot(
            data_base,
            P4_PMP_USER_REGION_SIZE,
            &data_address))
        return false;

    if (!p4_pmp_read_entry(9, &code) ||
        !p4_pmp_read_entry(10, &data) ||
        !p4_pmp_read_entry(11, &next))
        return false;

    /* Both entries must be unused and unlocked */
    if (code.config != P4_PMP_OFF ||
        data.config != P4_PMP_OFF)
        return false;

    /*
     * A locked TOR entry also locks the address
     * register of its preceding entry.
     */
    if ((next.config &
         (P4_PMP_L | P4_PMP_A_MASK)) ==
         (P4_PMP_L | P4_PMP_TOR))
        return false;

    old_config = READ_CSR(pmpcfg2);
    old_address9 = READ_CSR(pmpaddr9);
    old_address10 = READ_CSR(pmpaddr10);

    WRITE_CSR(pmpaddr9, code_address);
    WRITE_CSR(pmpaddr10, data_address);

    new_config = old_config;

    /* Preserve PMP entries 8 and 11 */
    new_config &= ~0x00FFFF00U;

    /* Entry 9: RX */
    new_config |=
        (P4_PMP_NAPOT | P4_PMP_R | P4_PMP_X)
        << 8U;

    /* Entry 10: RW */
    new_config |=
        (P4_PMP_NAPOT | P4_PMP_R | P4_PMP_W)
        << 16U;

    WRITE_CSR(pmpcfg2, new_config);

    __asm__ volatile ("fence rw, rw" ::: "memory");
    __asm__ volatile ("fence.i" ::: "memory");

    /* Verify CSR readback */
    if (READ_CSR(pmpaddr9) != code_address ||
        READ_CSR(pmpaddr10) != data_address ||
        READ_CSR(pmpcfg2) != new_config) {

        /* Roll back the configuration */
        WRITE_CSR(pmpcfg2, old_config);
        WRITE_CSR(pmpaddr9, old_address9);
        WRITE_CSR(pmpaddr10, old_address10);

        __asm__ volatile (
            "fence rw, rw" ::: "memory"
        );

        __asm__ volatile (
            "fence.i" ::: "memory"
        );

        if (READ_CSR(pmpcfg2) != old_config ||
            READ_CSR(pmpaddr9) != old_address9 ||
            READ_CSR(pmpaddr10) != old_address10)
            p4_pmp_fatal("PMP rollback failed");

        return false;
    }

    esp_rom_printf(
        "[PMP] User code base: 0x%08x\n",
        (uint32_t)code_base
    );

    esp_rom_printf(
        "[PMP] User data base: 0x%08x\n",
        (uint32_t)data_base
    );

    esp_rom_printf(
        "[PMP] PMPADDR9:  0x%08x\n",
        READ_CSR(pmpaddr9)
    );

    esp_rom_printf(
        "[PMP] PMPADDR10: 0x%08x\n",
        READ_CSR(pmpaddr10)
    );

    esp_rom_printf(
        "[PMP] PMPCFG2:   0x%08x\n",
        READ_CSR(pmpcfg2)
    );

    esp_rom_printf("[PMP-03] User regions configured\n");

    return true;
}

void IRAM_ATTR p4_pmp_test(void)
{
    uint32_t encoded;
    p4_pmp_entry_t code;
    p4_pmp_entry_t data;

    esp_rom_printf("\n[PMP] Starting PMP tests\n");

    p4_pmp_dump();

    if (!p4_pmp_read_entry(9, &code) ||
        !p4_pmp_read_entry(10, &data))
        p4_pmp_fatal("Cannot read user entries");

    if (code.config != P4_PMP_OFF ||
        data.config != P4_PMP_OFF)
        p4_pmp_fatal("User entries unavailable");

    esp_rom_printf("[PMP-01] Entries 9 and 10 available\n");

    /* Known NAPOT encoding */
    if (!p4_pmp_encode_napot(
            0x48000000U,
            65536U,
            &encoded) ||
        encoded != 0x12001FFFU)
        p4_pmp_fatal("Invalid NAPOT encoding");

    /* Reject invalid alignment */
    if (p4_pmp_encode_napot(
            0x48000080U,
            65536U,
            &encoded))
        p4_pmp_fatal("Misaligned region accepted");

    /* Reject non-power-of-two size */
    if (p4_pmp_encode_napot(
            0x48000000U,
            60000U,
            &encoded))
        p4_pmp_fatal("Invalid size accepted");

    /* Reject region below hardware granularity */
    if (p4_pmp_encode_napot(
            0x48000000U,
            64U,
            &encoded))
        p4_pmp_fatal("Invalid granularity accepted");

    esp_rom_printf("[PMP-02] NAPOT encoding OK\n");
}

