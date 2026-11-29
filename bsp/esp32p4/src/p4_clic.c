#include "p4_clic.h"
#include "p4_mmio.h"
#include "p4_trap.h"
#include "p4_systimer.h"

#include "esp_attr.h"
#include "esp_rom_sys.h"

#include "soc/interrupts.h"

#define READ_CSR(csr)                         \
    ({                                        \
        uint32_t value;                       \
        __asm__ volatile ("csrr %0, " #csr     \
                          : "=r"(value));     \
        value;                                \
    })

#define P4_CLIC_TEST_TIMEOUT 10000000U

_Static_assert(
    P4_SW_INTR0_SOURCE == ETS_FROM_CPU_INTR0_SOURCE,
    "Invalid software interrupt source"
);

static volatile uint32_t irq_count;
static volatile uint32_t irq_mcause;
static volatile uint32_t irq_level;

static uint32_t old_mtvt;

static IRAM_ATTR __attribute__((noreturn))
void p4_clic_fatal(const char *reason)
{
    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    esp_rom_printf("\n[CLIC] FATAL: %s\n", reason);

    for (;;) {
        __asm__ volatile ("wfi");
    }
}

void IRAM_ATTR p4_clic_enable(uint32_t irq)
{
    if (irq >= P4_CLIC_IRQ_COUNT)
        p4_clic_fatal("Invalid IRQ");

    p4_mmio_write8(P4_CLIC_IE(irq), 1);
    p4_mmio_fence();
}

void IRAM_ATTR p4_clic_disable(uint32_t irq)
{
    if (irq >= P4_CLIC_IRQ_COUNT)
        p4_clic_fatal("Invalid IRQ");

    p4_mmio_write8(P4_CLIC_IE(irq), 0);
    p4_mmio_fence();
}

bool IRAM_ATTR p4_clic_is_pending(uint32_t irq)
{
    if (irq >= P4_CLIC_IRQ_COUNT)
        p4_clic_fatal("Invalid IRQ");

    return (p4_mmio_read8(P4_CLIC_IP(irq)) & 1U) != 0;
}

void IRAM_ATTR p4_clic_set_priority(uint32_t irq,
                                    uint32_t priority)
{
    if (irq >= P4_CLIC_IRQ_COUNT ||
        priority > P4_CLIC_MAX_PRIORITY)
        p4_clic_fatal("Invalid IRQ priority");

    p4_mmio_write8(
        P4_CLIC_CTL(irq),
        P4_CLIC_ENCODE_LEVEL(priority)
    );

    p4_mmio_fence();
}

void IRAM_ATTR p4_clic_set_threshold(uint32_t priority)
{
    uint32_t value;

    if (priority > P4_CLIC_MAX_PRIORITY)
        p4_clic_fatal("Invalid threshold");

    value = p4_mmio_read32(P4_CLIC_THRESHOLD);

    value &= 0x00FFFFFFU;

    value |= P4_CLIC_ENCODE_LEVEL(priority) << 24;

    p4_mmio_write32(P4_CLIC_THRESHOLD, value);

    p4_mmio_fence();

    /* Required hardware readback */
    (void)p4_mmio_read32(P4_CLIC_THRESHOLD);
}

uint32_t IRAM_ATTR p4_clic_get_level(void)
{
    return (READ_CSR(0x346) >> 24) & 0xFFU;
}

void IRAM_ATTR p4_clic_init(void)
{
    uint32_t info;
    uint32_t config;
    uint32_t mtvt;
    uint32_t irq_total;
    uint32_t ctl_bits;

    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    esp_rom_printf("\n[CLIC] Initializing native controller\n");

    info = p4_mmio_read32(P4_CLIC_INFO);

    irq_total = info & P4_CLIC_INFO_IRQ_MASK;

    ctl_bits = (info >> P4_CLIC_INFO_CTL_SHIFT)
               & P4_CLIC_INFO_CTL_MASK;

    esp_rom_printf("[CLIC] INFO: 0x%08x\n", info);
    esp_rom_printf("[CLIC] IRQ count: %u\n", irq_total);
    esp_rom_printf("[CLIC] Priority bits: %u\n", ctl_bits);

    if (irq_total != P4_CLIC_IRQ_COUNT || ctl_bits != 3)
        p4_clic_fatal("Unexpected hardware configuration");

    /* Disable all maskable CLIC entries */
    for (uint32_t i = 0; i < P4_CLIC_IRQ_COUNT; i++)
        p4_clic_disable(i);

    config = p4_mmio_read32(P4_CLIC_CONFIG);

    config &= ~P4_CLIC_NLBITS_MASK;

    config |= P4_CLIC_NLBITS << P4_CLIC_NLBITS_SHIFT;

    p4_mmio_write32(P4_CLIC_CONFIG, config);

    p4_mmio_fence();

    old_mtvt = READ_CSR(0x307);

    mtvt = (uint32_t)(uintptr_t)p4_clic_vectors;

    if (mtvt & 0x3FU)
        p4_clic_fatal("Invalid MTVT alignment");

    __asm__ volatile (
        "csrw 0x307, %0"
        :
        : "r"(mtvt)
        : "memory"
    );

    __asm__ volatile ("fence.i" ::: "memory");

    if (READ_CSR(0x307) != mtvt)
        p4_clic_fatal("MTVT verification failed");

    esp_rom_printf("[CLIC] Old MTVT: 0x%08x\n", old_mtvt);
    esp_rom_printf("[CLIC] New MTVT: 0x%08x\n", mtvt);

    esp_rom_printf("[CLIC-01] Native MTVT installed\n");

    config = p4_mmio_read32(P4_CLIC_CONFIG);

    if (((config & P4_CLIC_NLBITS_MASK) >>
          P4_CLIC_NLBITS_SHIFT) != P4_CLIC_NLBITS)
        p4_clic_fatal("NLBITS verification failed");

    esp_rom_printf("[CLIC-02] Configuration OK\n");

    p4_clic_set_threshold(0);
}

bool IRAM_ATTR p4_clic_dispatch(uint32_t mcause)
{
    uint32_t irq = mcause & P4_MCAUSE_CODE_MASK;

    switch (irq) {

    case P4_SW_INTR0_IRQ:

        irq_mcause = mcause;
        irq_level = p4_clic_get_level();

        /* Acknowledge software interrupt */
        p4_mmio_write32(P4_SW_INTR0_REG, 0);

        p4_mmio_fence();

        (void)p4_mmio_read32(P4_SW_INTR0_REG);

        /* Software IRQ is a single-shot test */
        p4_clic_disable(irq);

        irq_count++;

        return true;

    case P4_SYSTIMER_TARGET0_IRQ:

        return p4_systimer_irq_handler(mcause);

    default:

        return false;
    }
}

void IRAM_ATTR p4_clic_test(void)
{
    uint32_t irq = P4_SW_INTR0_IRQ;
    uint32_t route;
    uint32_t old_level;
    uint32_t new_level;
    uint32_t timeout;
    uint8_t attr;
    uint8_t ctl;

    esp_rom_printf("\n[CLIC] Starting software IRQ test\n");

    esp_rom_printf("[CLIC] Software IRQ source: %u\n",
               (unsigned int)P4_SW_INTR0_SOURCE);

    esp_rom_printf("[CLIC] Matrix register: 0x%08x\n",
               (uint32_t)P4_INT_MATRIX_REG(P4_SW_INTR0_SOURCE));

    irq_count = 0;
    irq_mcause = 0;
    irq_level = 0;

    /* Ensure source is inactive */
    p4_mmio_write32(P4_SW_INTR0_REG, 0);

    /* Check for another source routed to this IRQ */
    for (uint32_t src = 0; src < ETS_MAX_INTR_SOURCE; src++) {

        if (src == P4_SW_INTR0_SOURCE)
            continue;

        route = p4_mmio_read32(P4_INT_MATRIX_REG(src));

        if ((route & P4_INT_MATRIX_MASK) == irq)
            p4_clic_fatal("Selected IRQ already routed");
    }

    /* Route software source to CLIC entry */
    route = p4_mmio_read32(
        P4_INT_MATRIX_REG(P4_SW_INTR0_SOURCE)
    );

    route &= ~P4_INT_MATRIX_MASK;
    route |= irq;

    p4_mmio_write32(
        P4_INT_MATRIX_REG(P4_SW_INTR0_SOURCE),
        route
    );

    /* Level-triggered, hardware vectored */
    attr = p4_mmio_read8(P4_CLIC_ATTR(irq));

    attr &= ~(P4_CLIC_ATTR_TRIG_MASK |
              P4_CLIC_ATTR_SHV);

    attr |= P4_CLIC_ATTR_SHV;

    p4_mmio_write8(P4_CLIC_ATTR(irq), attr);

    p4_clic_set_priority(irq, P4_SW_INTR0_PRIORITY);

    ctl = p4_mmio_read8(P4_CLIC_CTL(irq));

    if ((ctl >> P4_CLIC_PRIORITY_SHIFT) !=
        P4_SW_INTR0_PRIORITY)
        p4_clic_fatal("Priority verification failed");

    esp_rom_printf("[CLIC-03] Priority configuration OK\n");

    p4_clic_enable(irq);

    if (!(p4_mmio_read8(P4_CLIC_IE(irq)) & 1U))
        p4_clic_fatal("IRQ enable failed");

    p4_clic_disable(irq);

    if (p4_mmio_read8(P4_CLIC_IE(irq)) & 1U)
        p4_clic_fatal("IRQ disable failed");

    esp_rom_printf("[CLIC-04] Enable/disable OK\n");

    old_level = p4_clic_get_level();

    p4_clic_enable(irq);

    /* Generate IRQ with global interrupts disabled */
    p4_mmio_write32(P4_SW_INTR0_REG, 1);

    p4_mmio_fence();

    timeout = P4_CLIC_TEST_TIMEOUT;

    while (!p4_clic_is_pending(irq) && timeout)
        timeout--;

    if (!timeout)
        p4_clic_fatal("Interrupt did not become pending");

    esp_rom_printf("[CLIC-05] Software IRQ pending\n");

    /* Allow delivery */
    __asm__ volatile ("csrsi mstatus, 8" ::: "memory");

    timeout = P4_CLIC_TEST_TIMEOUT;

    while (irq_count == 0 && timeout) {
        timeout--;
        __asm__ volatile ("nop");
    }

    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    if (irq_count != 1)
        p4_clic_fatal("Unexpected interrupt count");

    if (!(irq_mcause & P4_MCAUSE_INTERRUPT))
        p4_clic_fatal("Invalid interrupt cause");

    if ((irq_mcause & P4_MCAUSE_CODE_MASK) != irq)
        p4_clic_fatal("Unexpected interrupt number");

    if (p4_mmio_read32(P4_SW_INTR0_REG) & 1U)
        p4_clic_fatal("Source acknowledgement failed");

    timeout = P4_CLIC_TEST_TIMEOUT;

    while (p4_clic_is_pending(irq) && timeout)
        timeout--;

    if (!timeout)
        p4_clic_fatal("Interrupt remains pending");

    esp_rom_printf("[CLIC-06] Interrupt captured\n");
    esp_rom_printf("  mcause: 0x%08x\n", irq_mcause);
    esp_rom_printf("  IRQ: %u\n", irq);
    esp_rom_printf("  Handler MIL: 0x%02x\n", irq_level);

    new_level = p4_clic_get_level();

    esp_rom_printf("  Previous MIL: 0x%02x\n", old_level);
    esp_rom_printf("  Restored MIL: 0x%02x\n", new_level);

    if (old_level != new_level)
        p4_clic_fatal("Interrupt level not restored");

    esp_rom_printf("[CLIC-07] MRET priority restoration OK\n");
    esp_rom_printf("[CLIC] Total interrupts: %u\n", irq_count);
    esp_rom_printf("[CLIC] SUCCESS\n");
}

