#include "p4_handoff.h"
#include "p4_clic.h"
#include "p4_systimer.h"
#include "p4_mmio.h"

#include "esp_rom_sys.h"

#define HANDOFF_MSTATUS_MIE  (1U << 3)
#define HANDOFF_MSTATUS_MPRV (1U << 17)

#define HANDOFF_CLIC_IRQS    48U
#define HANDOFF_TIMER_ALARMS 0x07U
#define HANDOFF_TIMER_ENABLE (0x07U << 22)

#define READ_CSR(reg)                        \
    ({                                       \
        uint32_t value;                      \
        __asm__ volatile (                   \
            "csrr %0, " #reg                 \
            : "=r"(value));                  \
        value;                               \
    })

static bool handoff_prepared;

static bool handoff_error(const char *message)
{
    esp_rom_printf(
        "[HANDOFF] ERROR: %s\n", message
    );

    return false;
}

bool p4_handoff_prepare(void)
{
    uint32_t value;

    handoff_prepared = false;

    esp_rom_printf(
        "\n[HANDOFF] Preparing Linux context\n"
    );

    /*
     * Disable global interrupts and MPRV.
     */
    __asm__ volatile (
        "csrc mstatus, %0"
        :
        : "r"(HANDOFF_MSTATUS_MIE |
              HANDOFF_MSTATUS_MPRV)
        : "memory"
    );

    __asm__ volatile (
        "csrw mscratch, zero"
        ::: "memory"
    );

    esp_rom_printf(
        "[HANDOFF-01] CPU context prepared\n"
    );

    /*
     * Mask every CLIC interrupt.
     * Preserve MTVEC and MTVT until Linux
     * installs its own trap vectors.
     */
    for (uint32_t irq = 0;
         irq < HANDOFF_CLIC_IRQS;
         irq++) {

        p4_clic_disable(irq);
    }

    p4_clic_set_threshold(0);

    p4_mmio_fence();

    esp_rom_printf(
        "[HANDOFF-02] All CLIC IRQs masked\n"
    );

    /*
     * Ensure SYSTIMER registers are accessible.
     * Reuse the native BSP initialization.
     */
    p4_systimer_init();

    /*
     * Disable all timer interrupts.
     */
    p4_mmio_write32(
        P4_SYSTIMER_INT_ENA, 0
    );

    /*
     * Disable all three alarm comparators.
     * Preserve the free-running counter.
     */
    value = p4_mmio_read32(
        P4_SYSTIMER_CONF
    );

    value &= ~HANDOFF_TIMER_ENABLE;

    p4_mmio_write32(
        P4_SYSTIMER_CONF, value
    );

    /*
     * Clear pending timer interrupts.
     */
    p4_mmio_write32(
        P4_SYSTIMER_INT_CLR,
        HANDOFF_TIMER_ALARMS
    );

    p4_mmio_fence();

    esp_rom_printf(
        "[HANDOFF-03] SYSTIMER alarms disabled\n"
    );

    /*
     * Preserve PMP and PMA configuration.
     * Linux starts in machine mode.
     */
    esp_rom_printf(
        "[HANDOFF-04] PMP/PMA preserved\n"
    );

    __asm__ volatile (
        "fence rw, rw\n"
        "fence.i\n"
        ::: "memory"
    );

    handoff_prepared = true;

    return true;
}

bool p4_handoff_validate(void)
{
    uint32_t mstatus = READ_CSR(mstatus);
    uint32_t mhartid = READ_CSR(mhartid);
    uint32_t mscratch = READ_CSR(mscratch);
    uint32_t mtvec = READ_CSR(mtvec);

    if (!handoff_prepared)
        return handoff_error("Not prepared");

    if (mhartid != P4_HANDOFF_HART_ID)
        return handoff_error("Invalid hart ID");

    if (mstatus & HANDOFF_MSTATUS_MIE)
        return handoff_error("MIE enabled");

    if (mstatus & HANDOFF_MSTATUS_MPRV)
        return handoff_error("MPRV enabled");

    if (mscratch != 0)
        return handoff_error("Invalid MSCRATCH");

    if ((mtvec & 3U) != 3U)
        return handoff_error("Invalid MTVEC mode");

    esp_rom_printf(
        "[HANDOFF-05] CPU CSR validation OK\n"
    );

    /*
     * CLIC interrupt-enable byte:
     * base + 4 * irq + 1.
     */
    for (uint32_t irq = 0;
         irq < HANDOFF_CLIC_IRQS;
         irq++) {

        uintptr_t address =
            0x20801000U + 4U * irq + 1U;

        if (p4_mmio_read8(address) & 1U)
            return handoff_error("CLIC IRQ enabled");
    }

    esp_rom_printf(
        "[HANDOFF-06] CLIC validation OK\n"
    );

    if (p4_mmio_read32(P4_SYSTIMER_INT_ENA)
        & HANDOFF_TIMER_ALARMS)
        return handoff_error("Timer IRQ enabled");

    if (p4_mmio_read32(P4_SYSTIMER_CONF)
        & HANDOFF_TIMER_ENABLE)
        return handoff_error("Timer alarm enabled");

    if (p4_mmio_read32(P4_SYSTIMER_INT_RAW)
        & HANDOFF_TIMER_ALARMS)
        return handoff_error("Timer IRQ pending");

    esp_rom_printf(
        "[HANDOFF-07] SYSTIMER validation OK\n"
    );

    esp_rom_printf(
        "\n[HANDOFF] Final CPU context\n"
    );

    esp_rom_printf(
        "  mhartid  : 0x%08x\n", mhartid
    );

    esp_rom_printf(
        "  mstatus  : 0x%08x\n", mstatus
    );

    esp_rom_printf(
        "  mscratch : 0x%08x\n", mscratch
    );

    esp_rom_printf(
        "  mtvec    : 0x%08x\n", mtvec
    );

    esp_rom_printf(
        "  mcause   : 0x%08x\n",
        READ_CSR(mcause)
    );

    esp_rom_printf(
        "  mintstatus: 0x%08x\n",
        READ_CSR(0x346)
    );

    esp_rom_printf(
        "  pmpcfg0  : 0x%08x\n",
        READ_CSR(pmpcfg0)
    );

    esp_rom_printf(
        "  pmpcfg1  : 0x%08x\n",
        READ_CSR(pmpcfg1)
    );

    esp_rom_printf(
        "  pmpcfg2  : 0x%08x\n",
        READ_CSR(pmpcfg2)
    );

    esp_rom_printf(
        "  pmpcfg3  : 0x%08x\n",
        READ_CSR(pmpcfg3)
    );

    esp_rom_printf(
        "\n[HANDOFF] Planned Linux entry\n"
    );

    esp_rom_printf(
        "  a0 : 0x%08x\n",
        P4_HANDOFF_HART_ID
    );

    esp_rom_printf(
        "  a1 : 0x%08x\n",
        P4_HANDOFF_DTB_ADDR
    );

    esp_rom_printf(
        "  PC : 0x%08x\n",
        P4_HANDOFF_KERNEL_ADDR
    );

    esp_rom_printf(
        "[HANDOFF] VALIDATION SUCCESS\n"
    );

    return true;
}

