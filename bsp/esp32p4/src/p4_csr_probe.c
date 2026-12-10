/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * P4Linux protected CSR probing.
 */

#include <stdint.h>
#include <stddef.h>

#include "esp_attr.h"
#include "esp_rom_sys.h"

#include "p4_csr_probe.h"

#define P4_DECLARE_PROBE(name)                     \
    extern int p4_probe_##name(uint32_t *value);   \
    extern const char p4_probe_##name##_pc[];      \
    extern const char p4_probe_##name##_resume[]

P4_DECLARE_PROBE(misa);
P4_DECLARE_PROBE(mcounteren);
P4_DECLARE_PROBE(mcountinhibit);
P4_DECLARE_PROBE(mcycle);
P4_DECLARE_PROBE(mcycleh);
P4_DECLARE_PROBE(cycle);
P4_DECLARE_PROBE(cycleh);
P4_DECLARE_PROBE(illegal);

typedef struct {
    uint32_t csr;
    const char *name;
    int (*read)(uint32_t *);
    const char *pc;
    const char *resume;
} p4_csr_descriptor_t;

#define P4_PROBE_DESC(reg, name) { \
    reg,                          \
    #name,                        \
    p4_probe_##name,              \
    p4_probe_##name##_pc,         \
    p4_probe_##name##_resume      \
}

static const p4_csr_descriptor_t probes[] = {
    P4_PROBE_DESC(P4_CSR_MISA, misa),
    P4_PROBE_DESC(P4_CSR_MCOUNTEREN, mcounteren),
    P4_PROBE_DESC(P4_CSR_MCOUNTINHIBIT, mcountinhibit),
    P4_PROBE_DESC(P4_CSR_MCYCLE, mcycle),
    P4_PROBE_DESC(P4_CSR_MCYCLEH, mcycleh),
    P4_PROBE_DESC(P4_CSR_CYCLE, cycle),
    P4_PROBE_DESC(P4_CSR_CYCLEH, cycleh)
};

static const p4_csr_descriptor_t illegal_probe =
    P4_PROBE_DESC(0xffffffffU, illegal);

static volatile uint32_t probe_active;
static volatile uint32_t probe_pc;
static volatile uint32_t probe_resume;
static volatile uint32_t probe_faults;

static inline void probe_barrier(void)
{
    __asm__ volatile("fence rw, rw" ::: "memory");
}

static int probe_execute(
    const p4_csr_descriptor_t *desc,
    uint32_t *value)
{
    uint32_t status;
    int rc;

    if (!desc || !value)
        return P4_CSR_INVALID;

    __asm__ volatile(
        "csrrci %0, mstatus, 8"
        : "=r"(status)
        :
        : "memory"
    );

    if (probe_active) {
        if (status & 8U)
            __asm__ volatile(
                "csrsi mstatus, 8" ::: "memory"
            );

        return P4_CSR_INVALID;
    }

    probe_pc = (uint32_t)(uintptr_t)desc->pc;
    probe_resume = (uint32_t)(uintptr_t)desc->resume;

    probe_barrier();

    probe_active = 1;

    probe_barrier();

    rc = desc->read(value);

    probe_barrier();

    probe_active = 0;
    probe_pc = 0;
    probe_resume = 0;

    probe_barrier();

    if (status & 8U)
        __asm__ volatile(
            "csrsi mstatus, 8" ::: "memory"
        );

    return rc;
}

int p4_csr_probe_read(uint32_t csr, uint32_t *value)
{
    for (size_t i = 0;
         i < sizeof(probes) / sizeof(probes[0]);
         i++) {

        if (probes[i].csr == csr)
            return probe_execute(&probes[i], value);
    }

    return P4_CSR_INVALID;
}

int IRAM_ATTR p4_csr_probe_handle_trap(
    p4_trap_frame_t *frame)
{
    if (!probe_active)
        return 0;

    if (frame->mcause & P4_MCAUSE_INTERRUPT)
        return 0;

    if ((frame->mcause & P4_MCAUSE_REASON_MASK)
        != P4_EXC_ILLEGAL_INSN)
        return 0;

    if (frame->mepc != probe_pc)
        return 0;

    frame->mepc = probe_resume;

    probe_faults++;

    return 1;
}

void p4_csr_probe_test(void)
{
    uint32_t value;
    uint32_t before;
    int rc;

    esp_rom_printf("\n[P4CSR] Protected CSR tests\n");

    value = 0;

    rc = p4_csr_probe_read(P4_CSR_MISA, &value);

    if (rc != P4_CSR_OK || value == 0) {
        esp_rom_printf("[P4CSR] CSR01: FAIL\n");
        return;
    }

    esp_rom_printf(
        "[P4CSR] CSR01 misa=0x%08x: PASS\n",
        (unsigned int)value
    );

    before = probe_faults;
    value = 0xa5a5a5a5U;

    rc = probe_execute(&illegal_probe, &value);

    if (rc != P4_CSR_UNSUPPORTED ||
        value != 0xa5a5a5a5U ||
        probe_faults != before + 1U) {

        esp_rom_printf("[P4CSR] CSR02: FAIL\n");
        return;
    }

    esp_rom_printf(
        "[P4CSR] CSR02 Illegal instruction recovery: PASS\n"
    );

    for (size_t i = 1;
         i < sizeof(probes) / sizeof(probes[0]);
         i++) {

        value = 0xa5a5a5a5U;
        before = probe_faults;

        rc = p4_csr_probe_read(
            probes[i].csr, &value
        );

        if (rc == P4_CSR_OK &&
            probe_faults == before) {

            esp_rom_printf(
                "[P4CSR] %s (0x%03x): "
                "SUPPORTED value=0x%08x\n",
                probes[i].name,
                (unsigned int)probes[i].csr,
                (unsigned int)value
            );

        } else if (rc == P4_CSR_UNSUPPORTED &&
                   value == 0xa5a5a5a5U &&
                   probe_faults == before + 1U) {

            esp_rom_printf(
                "[P4CSR] %s (0x%03x): UNSUPPORTED\n",
                probes[i].name,
                (unsigned int)probes[i].csr
            );

        } else {
            esp_rom_printf(
                "[P4CSR] %s: FAIL rc=%d\n",
                probes[i].name, rc
            );

            return;
        }
    }

    esp_rom_printf(
        "[P4CSR] Recovered exceptions: %u\n",
        (unsigned int)probe_faults
    );

    esp_rom_printf(
        "[P4CSR] ALL PROTECTED CSR TESTS PASSED\n"
    );
}

/*
 * Temporary machine-mode diagnostic context.
 *
 * Single-core operation with interrupts disabled.
 */

#define P4_CONTEXT_READ(csr)                 \
    ({                                       \
        uint32_t v;                          \
        __asm__ volatile ("csrr %0, " #csr   \
                          : "=r"(v)          \
                          :                  \
                          : "memory");       \
        v;                                   \
    })

#define P4_CONTEXT_WRITE(csr, value)         \
    __asm__ volatile ("csrw " #csr ", %0"    \
                      :                      \
                      : "r"(value)           \
                      : "memory")

void p4_csr_probe_run(void)
{
    uint32_t old_status;
    uint32_t old_mtvec;
    uint32_t old_mscratch;
    uint32_t old_mtvt;
    uint32_t old_mintstatus;
    uint32_t old_mie;
    uint32_t old_mip;

    __asm__ volatile(
        "csrrci %0, mstatus, 8"
        : "=r"(old_status)
        :
        : "memory"
    );

    old_mtvec      = P4_CONTEXT_READ(mtvec);
    old_mscratch   = P4_CONTEXT_READ(mscratch);
    old_mtvt       = P4_CONTEXT_READ(0x307);
    old_mintstatus = P4_CONTEXT_READ(0x346);
    old_mie        = P4_CONTEXT_READ(mie);
    old_mip        = P4_CONTEXT_READ(mip);

    esp_rom_printf(
        "[P4CSR] Original MTVEC: 0x%08x\n",
        (unsigned int)old_mtvec);

    esp_rom_printf(
        "[P4CSR] Original MTVT: 0x%08x\n",
        (unsigned int)old_mtvt);

    esp_rom_printf(
        "[P4CSR] Original MINTSTATUS: 0x%08x\n",
        (unsigned int)old_mintstatus);

    /*
     * This diagnostic is intended for the quiescent
     * Flight Recorder command loop only.
     */
    if ((old_status & 8U) ||
        (old_mintstatus >> 24) != 0U) {

        esp_rom_printf(
            "[P4CSR] Unsafe execution context: ABORT\n");

        if (old_status & 8U)
            __asm__ volatile(
                "csrsi mstatus, 8" ::: "memory");

        return;
    }

    p4_trap_init();

    p4_csr_probe_test();

    __asm__ volatile(
        "csrci mstatus, 8" ::: "memory");

    P4_CONTEXT_WRITE(mtvec, old_mtvec);
    P4_CONTEXT_WRITE(mscratch, old_mscratch);

    __asm__ volatile(
        "fence rw, rw\n"
        "fence.i"
        ::: "memory"
    );

    /*
     * Restore mstatus with MIE still disabled.
     */
    P4_CONTEXT_WRITE(mstatus, old_status & ~8U);

    if (P4_CONTEXT_READ(mtvec) != old_mtvec ||
        P4_CONTEXT_READ(mscratch) != old_mscratch ||
        P4_CONTEXT_READ(0x307) != old_mtvt ||
        P4_CONTEXT_READ(0x346) != old_mintstatus ||
        P4_CONTEXT_READ(mie) != old_mie ||
        P4_CONTEXT_READ(mstatus) != old_status) {

        esp_rom_printf(
            "[P4CSR] Context restoration: FAIL\n");

        for (;;)
            __asm__ volatile ("nop");
    }

    esp_rom_printf(
        "[P4CSR] Restored MTVEC: 0x%08x\n",
        (unsigned int)P4_CONTEXT_READ(mtvec));

    esp_rom_printf(
        "[P4CSR] Restored MINTSTATUS: 0x%08x\n",
        (unsigned int)P4_CONTEXT_READ(0x346));

    esp_rom_printf(
        "[P4CSR] MIP before=0x%08x after=0x%08x\n",
        (unsigned int)old_mip,
        (unsigned int)P4_CONTEXT_READ(mip));

    esp_rom_printf(
        "[P4CSR] Context restoration: PASS\n");
}
