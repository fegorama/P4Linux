#include "p4_systimer.h"
#include "p4_mmio.h"

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "soc/interrupts.h"

_Static_assert(
    P4_SYSTIMER_TARGET0_SOURCE ==
        ETS_SYSTIMER_TARGET0_INTR_SOURCE,
    "Invalid SYSTIMER interrupt source"
);

static IRAM_ATTR __attribute__((noreturn))
void p4_systimer_fatal(const char *reason)
{
    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    esp_rom_printf("\n[TIMER] FATAL: %s\n", reason);

    for (;;) {
        __asm__ volatile ("wfi");
    }
}

static inline void p4_systimer_set_bits(
    uint32_t reg, uint32_t mask)
{
    p4_mmio_write32(
        reg,
        p4_mmio_read32(reg) | mask
    );

    p4_mmio_fence();
}

static inline void p4_systimer_clear_bits(
    uint32_t reg, uint32_t mask)
{
    p4_mmio_write32(
        reg,
        p4_mmio_read32(reg) & ~mask
    );

    p4_mmio_fence();
}

static void p4_systimer_print_counter(
    const char *label, uint64_t value)
{
    esp_rom_printf(
        "%s0x%08x%08x\n",
        label,
        (uint32_t)(value >> 32),
        (uint32_t)value
    );
}

void IRAM_ATTR p4_systimer_init(void)
{
    uint32_t value;

    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    esp_rom_printf("\n[TIMER] Initializing native SYSTIMER\n");

    /* Enable APB register access */
    p4_systimer_set_bits(
        P4_HP_SOC_CLK_CTRL2,
        P4_SYSTIMER_APB_CLK_MASK
    );

    /* Enable peripheral clock and select XTAL */
    value = p4_mmio_read32(P4_HP_PERI_CLK_CTRL21);

    value &= ~P4_SYSTIMER_CLK_SRC_MASK;
    value |= P4_SYSTIMER_CLK_GATE_MASK;

    p4_mmio_write32(P4_HP_PERI_CLK_CTRL21, value);
    p4_mmio_fence();

    /* Verify that the peripheral is not in reset */
    if (p4_mmio_read32(P4_HP_RST_EN1) &
        P4_SYSTIMER_RESET_MASK) {
        p4_systimer_fatal("Peripheral held in reset");
    }

    /* Disable TARGET0 interrupt */
    p4_systimer_clear_bits(
        P4_SYSTIMER_INT_ENA,
        P4_SYSTIMER_ALARM0
    );

    /* Enable UNIT0 without resetting its value */
    value = p4_mmio_read32(P4_SYSTIMER_CONF);

    value |= P4_SYSTIMER_CLK_EN;
    value |= P4_SYSTIMER_UNIT0_EN;

    /* Disable TARGET0 during counter validation */
    value &= ~P4_SYSTIMER_TARGET0_EN;

    /* Prevent either CPU from stalling UNIT0 */
    value &= ~(P4_SYSTIMER_CORE0_STALL |
               P4_SYSTIMER_CORE1_STALL);

    p4_mmio_write32(P4_SYSTIMER_CONF, value);
    p4_mmio_fence();

    /* Clear any previous TARGET0 interrupt */
    p4_mmio_write32(
        P4_SYSTIMER_INT_CLR,
        P4_SYSTIMER_ALARM0
    );

    p4_mmio_fence();

    /* Verify clock configuration */
    if (!(p4_mmio_read32(P4_HP_SOC_CLK_CTRL2) &
          P4_SYSTIMER_APB_CLK_MASK)) {
        p4_systimer_fatal("APB clock disabled");
    }

    value = p4_mmio_read32(P4_HP_PERI_CLK_CTRL21);

    if (value & P4_SYSTIMER_CLK_SRC_MASK)
        p4_systimer_fatal("Unexpected clock source");

    if (!(value & P4_SYSTIMER_CLK_GATE_MASK))
        p4_systimer_fatal("Peripheral clock disabled");

    value = p4_mmio_read32(P4_SYSTIMER_CONF);

    if ((value & (P4_SYSTIMER_CLK_EN |
                  P4_SYSTIMER_UNIT0_EN)) !=
                 (P4_SYSTIMER_CLK_EN |
                  P4_SYSTIMER_UNIT0_EN)) {
        p4_systimer_fatal("UNIT0 not enabled");
    }

    esp_rom_printf("[TIMER] CONF: 0x%08x\n", value);

    esp_rom_printf("[TIMER] Clock source: XTAL\n");
    esp_rom_printf("[TIMER] Nominal frequency: %u Hz\n",
                   (uint32_t)P4_SYSTIMER_FREQ);

    esp_rom_printf("[TIMER] Counter width: 52 bits\n");

    esp_rom_printf("[TIMER-01] Initialization OK\n");
}

uint64_t IRAM_ATTR p4_systimer_read(void)
{
    uint32_t timeout;
    uint32_t lo;
    uint32_t hi;
    uint32_t lo_check;

    /* Request a hardware counter snapshot */
    p4_mmio_write32(
        P4_SYSTIMER_UNIT0_OP,
        P4_SYSTIMER_UPDATE
    );

    p4_mmio_fence();

    timeout = P4_SYSTIMER_TIMEOUT;

    while (!(p4_mmio_read32(P4_SYSTIMER_UNIT0_OP) &
             P4_SYSTIMER_VALID)) {

        if (--timeout == 0)
            p4_systimer_fatal("Snapshot timeout");
    }

    /* Read a consistent 52-bit counter value */
    timeout = P4_SYSTIMER_TIMEOUT;

    do {
        lo = p4_mmio_read32(P4_SYSTIMER_VALUE_LO);

        hi = p4_mmio_read32(P4_SYSTIMER_VALUE_HI)
             & P4_SYSTIMER_HIGH_MASK;

        lo_check = p4_mmio_read32(
            P4_SYSTIMER_VALUE_LO
        );

        if (--timeout == 0)
            p4_systimer_fatal("Unstable snapshot");

    } while (lo != lo_check);

    return ((uint64_t)hi << 32) | lo;
}

void IRAM_ATTR p4_systimer_test(void)
{
    uint64_t start;
    uint64_t end;
    uint64_t delta;
    uint64_t previous;
    uint64_t current;

    uint32_t moving_samples = 0;

    esp_rom_printf("\n[TIMER] Starting counter tests\n");

    start = p4_systimer_read();
    previous = start;

    /* Validate monotonic counter progression */
    for (uint32_t i = 0; i < 1000; i++) {

        current = p4_systimer_read();

        delta = (current - previous) &
                P4_SYSTIMER_COUNTER_MASK;

        if (delta > P4_SYSTIMER_FREQ)
            p4_systimer_fatal("Counter discontinuity");

        if (delta != 0)
            moving_samples++;

        previous = current;
    }

    end = p4_systimer_read();

    delta = (end - start) &
            P4_SYSTIMER_COUNTER_MASK;

    if (delta == 0 || moving_samples == 0)
        p4_systimer_fatal("Counter not advancing");

    p4_systimer_print_counter(
        "[TIMER] Initial counter: ", start
    );

    p4_systimer_print_counter(
        "[TIMER] Final counter:   ", end
    );

    p4_systimer_print_counter(
        "[TIMER] Elapsed ticks:   ", delta
    );

    esp_rom_printf(
        "[TIMER] Moving samples: %u/1000\n",
        moving_samples
    );

    esp_rom_printf("[TIMER-02] Counter snapshot OK\n");

    /* Compare against a nominal 100 ms ROM delay */
    start = p4_systimer_read();

    esp_rom_delay_us(100000);

    end = p4_systimer_read();

    delta = (end - start) &
            P4_SYSTIMER_COUNTER_MASK;

    esp_rom_printf(
        "[TIMER] Expected ticks: 1600000\n"
    );

    p4_systimer_print_counter(
        "[TIMER] Measured ticks: ", delta
    );

    /* Initial tolerance: +/- 5 percent */
    if (delta < 1520000ULL ||
        delta > 1680000ULL) {
        p4_systimer_fatal("Unexpected counter frequency");
    }

    esp_rom_printf(
        "[TIMER] Estimated frequency: %u Hz\n",
        (uint32_t)(delta * 10ULL)
    );

    esp_rom_printf("[TIMER] Frequency check OK\n");
    esp_rom_printf("[TIMER] COUNTER SUCCESS\n");
}

