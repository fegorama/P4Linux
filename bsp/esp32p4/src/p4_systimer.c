#include "p4_systimer.h"
#include "p4_mmio.h"
#include "p4_clic.h"
#include "p4_trap.h"

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "soc/interrupts.h"

_Static_assert(
    P4_SYSTIMER_TARGET0_SOURCE ==
        ETS_SYSTIMER_TARGET0_INTR_SOURCE,
    "Invalid SYSTIMER interrupt source"
);

_Static_assert(
    P4_SYSTIMER_TARGET0_IRQ >= P4_CLIC_EXT_OFFSET &&
    P4_SYSTIMER_TARGET0_IRQ < P4_CLIC_IRQ_COUNT,
    "Invalid SYSTIMER CLIC IRQ"
);

_Static_assert(
    P4_SYSTIMER_TARGET0_IRQ != P4_SW_INTR0_IRQ,
    "SYSTIMER IRQ conflicts with software IRQ"
);

static volatile uint32_t timer_irq_count;
static volatile uint32_t timer_irq_goal;
static volatile uint32_t timer_irq_mcause;
static volatile uint32_t timer_irq_level;

static volatile uint64_t timer_first_tick;
static volatile uint64_t timer_last_tick;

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

static void IRAM_ATTR p4_systimer_ack(void)
{
    p4_mmio_write32(
        P4_SYSTIMER_INT_CLR,
        P4_SYSTIMER_ALARM0
    );

    p4_mmio_fence();

    (void)p4_mmio_read32(P4_SYSTIMER_INT_RAW);
}

static void IRAM_ATTR p4_systimer_stop(void)
{
    p4_systimer_clear_bits(
        P4_SYSTIMER_CONF,
        P4_SYSTIMER_TARGET0_EN
    );

    p4_systimer_clear_bits(
        P4_SYSTIMER_INT_ENA,
        P4_SYSTIMER_ALARM0
    );

    p4_clic_disable(P4_SYSTIMER_TARGET0_IRQ);

    p4_systimer_ack();
}

void IRAM_ATTR p4_systimer_irq_init(void)
{
    uint32_t irq = P4_SYSTIMER_TARGET0_IRQ;
    uint32_t route;
    uint8_t attr;
    uint8_t ctl;

    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    esp_rom_printf(
        "\n[TIMER] Initializing TARGET0 interrupt\n"
    );

    p4_systimer_stop();

    /* Check for interrupt routing conflicts */
    for (uint32_t src = 0;
         src < ETS_MAX_INTR_SOURCE;
         src++) {

        if (src == P4_SYSTIMER_TARGET0_SOURCE)
            continue;

        route = p4_mmio_read32(
            P4_INT_MATRIX_REG(src)
        );

        if ((route & P4_INT_MATRIX_MASK) == irq)
            p4_systimer_fatal("CLIC IRQ already routed");
    }

    /* Connect TARGET0 to CLIC */
    route = p4_mmio_read32(
        P4_INT_MATRIX_REG(P4_SYSTIMER_TARGET0_SOURCE)
    );

    route &= ~P4_INT_MATRIX_MASK;
    route |= irq;

    p4_mmio_write32(
        P4_INT_MATRIX_REG(P4_SYSTIMER_TARGET0_SOURCE),
        route
    );

    p4_mmio_fence();

    route = p4_mmio_read32(
        P4_INT_MATRIX_REG(P4_SYSTIMER_TARGET0_SOURCE)
    );

    if ((route & P4_INT_MATRIX_MASK) != irq)
        p4_systimer_fatal("IRQ routing failed");

    /* Level-triggered, hardware vectored */
    attr = p4_mmio_read8(P4_CLIC_ATTR(irq));

    attr &= ~(P4_CLIC_ATTR_TRIG_MASK |
              P4_CLIC_ATTR_SHV);

    attr |= P4_CLIC_ATTR_SHV;

    p4_mmio_write8(P4_CLIC_ATTR(irq), attr);

    p4_clic_set_priority(
        irq,
        P4_SYSTIMER_IRQ_PRIORITY
    );

    ctl = p4_mmio_read8(P4_CLIC_CTL(irq));

    if ((ctl >> P4_CLIC_PRIORITY_SHIFT) !=
        P4_SYSTIMER_IRQ_PRIORITY) {

        p4_systimer_fatal("IRQ priority mismatch");
    }

    esp_rom_printf(
        "[TIMER] Interrupt source: %u\n",
        P4_SYSTIMER_TARGET0_SOURCE
    );

    esp_rom_printf(
        "[TIMER] Matrix register: 0x%08x\n",
        (uint32_t)P4_INT_MATRIX_REG(
            P4_SYSTIMER_TARGET0_SOURCE
        )
    );

    esp_rom_printf(
        "[TIMER] CLIC IRQ: %u\n", irq
    );

    esp_rom_printf(
        "[TIMER] IRQ priority: %u\n",
        P4_SYSTIMER_IRQ_PRIORITY
    );

    esp_rom_printf("[TIMER-04] IRQ routing OK\n");
}

static void IRAM_ATTR p4_systimer_start_periodic(
    uint32_t hz)
{
    uint32_t period;
    uint32_t config;

    if (hz == 0 || hz > P4_SYSTIMER_FREQ)
        p4_systimer_fatal("Invalid frequency");

    if ((P4_SYSTIMER_FREQ % hz) != 0)
        p4_systimer_fatal("Non-integer period");

    period = P4_SYSTIMER_FREQ / hz;

    if (period == 0 ||
        period > P4_SYSTIMER_PERIOD_MASK) {

        p4_systimer_fatal("Invalid alarm period");
    }

    p4_systimer_stop();

    /*
     * ESP32-P4 periodic comparator rearm workaround.
     *
     * Consecutive periodic rearming may stop interrupt
     * generation after the first event.
     *
     * Explicitly select one-shot mode before programming
     * periodic mode again. Keep UNIT0 running.
     *
     * Validated by REARM-C and REARM-D diagnostics.
     */

    config = p4_mmio_read32(
        P4_SYSTIMER_TARGET0_CONF
    );

    config &= ~P4_SYSTIMER_PERIOD_MODE;

    p4_mmio_write32(
        P4_SYSTIMER_TARGET0_CONF,
        config
    );

    p4_mmio_fence();
    p4_mmio_fence();

    config = p4_mmio_read32(
        P4_SYSTIMER_TARGET0_CONF
    );

    if (config & P4_SYSTIMER_PERIOD_MODE)
        p4_systimer_fatal("One-shot transition failed");

    p4_systimer_ack();

    config &= ~(P4_SYSTIMER_UNIT_SEL |
                P4_SYSTIMER_PERIOD_MODE |
                P4_SYSTIMER_PERIOD_MASK);

    /* Select UNIT0 and periodic mode */
    config |= P4_SYSTIMER_PERIOD_MODE;
    config |= period;

    p4_mmio_write32(
        P4_SYSTIMER_TARGET0_CONF,
        config
    );

    p4_mmio_fence();

    /* Commit alarm configuration */
    p4_mmio_write32(
        P4_SYSTIMER_COMP0_LOAD,
        1U
    );

    p4_mmio_fence();

    config = p4_mmio_read32(
        P4_SYSTIMER_TARGET0_CONF
    );

    if (!(config & P4_SYSTIMER_PERIOD_MODE))
        p4_systimer_fatal("Periodic mode failed");

    if (config & P4_SYSTIMER_UNIT_SEL)
        p4_systimer_fatal("Incorrect counter selected");

    if ((config & P4_SYSTIMER_PERIOD_MASK) != period)
        p4_systimer_fatal("Period verification failed");

    p4_systimer_ack();

    p4_systimer_set_bits(
        P4_SYSTIMER_INT_ENA,
        P4_SYSTIMER_ALARM0
    );

    p4_clic_enable(P4_SYSTIMER_TARGET0_IRQ);

    p4_systimer_set_bits(
        P4_SYSTIMER_CONF,
        P4_SYSTIMER_TARGET0_EN
    );
}

bool IRAM_ATTR p4_systimer_irq_handler(
    uint32_t mcause)
{
    uint64_t now;

    if (!(mcause & P4_MCAUSE_INTERRUPT))
        return false;

    if ((mcause & P4_MCAUSE_CODE_MASK) !=
        P4_SYSTIMER_TARGET0_IRQ) {

        return false;
    }

    if (!(p4_mmio_read32(P4_SYSTIMER_INT_ST) &
          P4_SYSTIMER_ALARM0)) {

        return false;
    }

    /* Acknowledge level-triggered interrupt */
    p4_systimer_ack();

    now = p4_systimer_read();

    timer_irq_mcause = mcause;
    timer_irq_level = p4_clic_get_level();

    if (timer_irq_count == 0)
        timer_first_tick = now;

    timer_last_tick = now;

    timer_irq_count++;

    /* Stop after the requested number of events */
    if (timer_irq_count >= timer_irq_goal)
        p4_systimer_stop();

    return true;
}

static void IRAM_ATTR p4_systimer_test_periodic(
    uint32_t hz,
    uint32_t count)
{
    uint64_t start;
    uint64_t elapsed;
    uint64_t expected;
    uint64_t tolerance;
    uint64_t period;
    uint64_t now;

    uint32_t old_level;
    uint32_t timeout;

    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    p4_systimer_stop();

    timer_irq_count = 0;
    timer_irq_goal = count;
    timer_irq_mcause = 0;
    timer_irq_level = 0;

    timer_first_tick = 0;
    timer_last_tick = 0;

    period = P4_SYSTIMER_FREQ / hz;

    esp_rom_printf(
        "\n[TIMER] Periodic test: %u Hz\n", hz
    );

    esp_rom_printf(
        "[TIMER] Period: %u ticks\n",
        (uint32_t)period
    );

    esp_rom_printf(
        "[TIMER] Expected interrupts: %u\n", count
    );

    old_level = p4_clic_get_level();

    start = p4_systimer_read();

    p4_systimer_start_periodic(hz);

    __asm__ volatile ("csrsi mstatus, 8" ::: "memory");

    /* Wait for completion, maximum 3 seconds */
    while (timer_irq_count < count) {

        /*
         * Protect the shared snapshot registers
         * against concurrent ISR access.
         */
        __asm__ volatile (
            "csrci mstatus, 8" ::: "memory"
        );

        now = p4_systimer_read();

        __asm__ volatile (
            "csrsi mstatus, 8" ::: "memory"
        );

        if (((now - start) &
             P4_SYSTIMER_COUNTER_MASK) >
             (3ULL * P4_SYSTIMER_FREQ)) {

            p4_systimer_fatal("Periodic IRQ timeout");
        }
    }

    __asm__ volatile ("csrci mstatus, 8" ::: "memory");

    p4_systimer_stop();

    if (timer_irq_count != count)
        p4_systimer_fatal("Unexpected IRQ count");

    if (!(timer_irq_mcause & P4_MCAUSE_INTERRUPT))
        p4_systimer_fatal("Invalid interrupt cause");

    if ((timer_irq_mcause & P4_MCAUSE_CODE_MASK) !=
        P4_SYSTIMER_TARGET0_IRQ) {

        p4_systimer_fatal("Invalid interrupt number");
    }

    if (timer_irq_level !=
        P4_CLIC_ENCODE_LEVEL(P4_SYSTIMER_IRQ_PRIORITY)) {

        p4_systimer_fatal("Unexpected handler MIL");
    }

    if (p4_clic_get_level() != old_level)
        p4_systimer_fatal("MIL restoration failed");

    /*
     * Measure the interval between first and last
     * interrupts, excluding the initial alarm phase.
     */
    elapsed = (timer_last_tick - timer_first_tick) &
              P4_SYSTIMER_COUNTER_MASK;

    expected = period * (count - 1U);

    /* Initial tolerance: +/- 1 percent */
    tolerance = expected / 100ULL;

    if (elapsed < expected - tolerance ||
        elapsed > expected + tolerance) {

        p4_systimer_fatal("Periodic timing mismatch");
    }

    timeout = P4_SYSTIMER_TIMEOUT;

    while (p4_clic_is_pending(
               P4_SYSTIMER_TARGET0_IRQ) &&
           timeout) {

        timeout--;
    }

    if (!timeout)
        p4_systimer_fatal("IRQ remains pending");

    if (p4_mmio_read32(P4_SYSTIMER_INT_RAW) &
        P4_SYSTIMER_ALARM0) {

        p4_systimer_fatal("Alarm remains pending");
    }

    esp_rom_printf(
        "[TIMER] Received interrupts: %u\n",
        timer_irq_count
    );

    esp_rom_printf(
        "[TIMER] mcause: 0x%08x\n",
        timer_irq_mcause
    );

    esp_rom_printf(
        "[TIMER] Handler MIL: 0x%02x\n",
        timer_irq_level
    );

    p4_systimer_print_counter(
        "[TIMER] Expected interval: ", expected
    );

    p4_systimer_print_counter(
        "[TIMER] Measured interval: ", elapsed
    );

    esp_rom_printf("[TIMER] Periodic timing OK\n");
    esp_rom_printf("[TIMER] IRQ acknowledgement OK\n");
    esp_rom_printf("[TIMER] Periodic test SUCCESS\n");
}

void IRAM_ATTR p4_systimer_irq_test(void)
{
    esp_rom_printf(
        "\n[TIMER] Starting periodic alarm tests\n"
    );

    p4_systimer_test_periodic(
        P4_SYSTIMER_TEST_HZ_LOW,
        10U
    );

    esp_rom_printf("[TIMER-05] 10 Hz test OK\n");

    p4_systimer_test_periodic(
        P4_SYSTIMER_TEST_HZ_HIGH,
        100U
    );

    esp_rom_printf("[TIMER-06] 100 Hz test OK\n");

    esp_rom_printf("[TIMER-07] Timing validation OK\n");
    esp_rom_printf("[TIMER-08] IRQ shutdown OK\n");

    esp_rom_printf("[TIMER] PERIODIC SUCCESS\n");
}

static inline uint32_t p4_systimer_irq_save(void)
{
    uint32_t flags;

    __asm__ volatile (
        "csrrci %0, mstatus, 8"
        : "=r"(flags)
        :
        : "memory"
    );

    return flags;
}

static inline void p4_systimer_irq_restore(
    uint32_t flags)
{
    if (flags & 8U) {
        __asm__ volatile (
            "csrsi mstatus, 8" ::: "memory"
        );
    }
}

static volatile uint64_t timer_oneshot_target;

static int IRAM_ATTR p4_systimer_arm_absolute(
    uint64_t target)
{
    uint64_t now;
    uint64_t remaining;
    uint32_t config;

    /* Caller must have interrupts disabled */
    p4_systimer_stop();

    target &= P4_SYSTIMER_COUNTER_MASK;

    now = p4_systimer_read();

    remaining = (target - now) &
                P4_SYSTIMER_COUNTER_MASK;

    if (remaining == 0 ||
        remaining > P4_SYSTIMER_MAX_DELTA) {

        return P4_SYSTIMER_EVENT_EXPIRED;
    }

    /* Select UNIT0 and one-shot mode */
    config = p4_mmio_read32(
        P4_SYSTIMER_TARGET0_CONF
    );

    config &= ~(P4_SYSTIMER_UNIT_SEL |
                P4_SYSTIMER_PERIOD_MODE |
                P4_SYSTIMER_PERIOD_MASK);

    p4_mmio_write32(
        P4_SYSTIMER_TARGET0_CONF,
        config
    );

    /* Write absolute 52-bit target */
    p4_mmio_write32(
        P4_SYSTIMER_TARGET0_HI,
        (uint32_t)(target >> 32) &
        P4_SYSTIMER_HIGH_MASK
    );

    p4_mmio_write32(
        P4_SYSTIMER_TARGET0_LO,
        (uint32_t)target
    );

    p4_mmio_fence();

    /* Commit comparator value */
    p4_mmio_write32(
        P4_SYSTIMER_COMP0_LOAD,
        1U
    );

    p4_mmio_fence();

    p4_systimer_ack();

    timer_irq_count = 0;
    timer_irq_goal = 1;
    timer_irq_mcause = 0;
    timer_irq_level = 0;

    timer_first_tick = 0;
    timer_last_tick = 0;
    timer_oneshot_target = target;

    /* Enable interrupt delivery */
    p4_systimer_set_bits(
        P4_SYSTIMER_INT_ENA,
        P4_SYSTIMER_ALARM0
    );

    p4_clic_enable(P4_SYSTIMER_TARGET0_IRQ);

    p4_systimer_set_bits(
        P4_SYSTIMER_CONF,
        P4_SYSTIMER_TARGET0_EN
    );

    /* Detect a deadline missed during programming */
    now = p4_systimer_read();

    remaining = (target - now) &
                P4_SYSTIMER_COUNTER_MASK;

    if (remaining == 0 ||
        remaining > P4_SYSTIMER_MAX_DELTA) {

        if (!(p4_mmio_read32(P4_SYSTIMER_INT_RAW) &
              P4_SYSTIMER_ALARM0)) {

            p4_systimer_stop();

            return P4_SYSTIMER_EVENT_EXPIRED;
        }
    }

    return P4_SYSTIMER_EVENT_OK;
}

int IRAM_ATTR p4_systimer_set_next_event(
    uint64_t delta)
{
    uint32_t flags;
    uint64_t target;
    int result;

    if (delta < P4_SYSTIMER_MIN_DELTA ||
        delta > P4_SYSTIMER_MAX_DELTA) {

        return P4_SYSTIMER_EVENT_INVAL;
    }

    flags = p4_systimer_irq_save();

    target = (p4_systimer_read() + delta) &
             P4_SYSTIMER_COUNTER_MASK;

    result = p4_systimer_arm_absolute(target);

    p4_systimer_irq_restore(flags);

    return result;
}

void IRAM_ATTR p4_systimer_cancel_event(void)
{
    uint32_t flags;

    flags = p4_systimer_irq_save();

    p4_systimer_stop();

    p4_systimer_irq_restore(flags);
}

static uint64_t IRAM_ATTR
p4_systimer_read_atomic(void)
{
    uint32_t flags;
    uint64_t value;

    flags = p4_systimer_irq_save();

    value = p4_systimer_read();

    p4_systimer_irq_restore(flags);

    return value;
}

static void IRAM_ATTR p4_systimer_wait_ticks(
    uint64_t ticks)
{
    uint64_t start = p4_systimer_read_atomic();

    while (((p4_systimer_read_atomic() - start) &
            P4_SYSTIMER_COUNTER_MASK) < ticks) {

        __asm__ volatile ("nop");
    }
}

static void IRAM_ATTR p4_systimer_wait_event(void)
{
    uint64_t start;
    uint64_t elapsed;

    start = p4_systimer_read_atomic();

    __asm__ volatile (
        "csrsi mstatus, 8" ::: "memory"
    );

    while (timer_irq_count == 0) {

        elapsed =
            (p4_systimer_read_atomic() - start) &
            P4_SYSTIMER_COUNTER_MASK;

        if (elapsed > P4_SYSTIMER_FREQ)
            p4_systimer_fatal("One-shot IRQ timeout");
    }

    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    if (timer_irq_count != 1)
        p4_systimer_fatal("Unexpected one-shot count");

    if (!(timer_irq_mcause & P4_MCAUSE_INTERRUPT))
        p4_systimer_fatal("Invalid one-shot cause");

    if ((timer_irq_mcause & P4_MCAUSE_CODE_MASK) !=
        P4_SYSTIMER_TARGET0_IRQ) {

        p4_systimer_fatal("Invalid one-shot IRQ");
    }

    if (timer_irq_level !=
        P4_CLIC_ENCODE_LEVEL(
            P4_SYSTIMER_IRQ_PRIORITY)) {

        p4_systimer_fatal("Invalid one-shot MIL");
    }

    if (p4_mmio_read32(P4_SYSTIMER_CONF) &
        P4_SYSTIMER_TARGET0_EN) {

        p4_systimer_fatal("Alarm still enabled");
    }

    if (p4_mmio_read32(P4_SYSTIMER_INT_ENA) &
        P4_SYSTIMER_ALARM0) {

        p4_systimer_fatal("Alarm IRQ still enabled");
    }
}

static void IRAM_ATTR p4_systimer_test_delay(
    uint32_t delay_us)
{
    uint64_t delta;
    uint64_t latency;
    uint64_t target;
    uint32_t old_level;

    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    delta = (uint64_t)delay_us * 16ULL;

    esp_rom_printf(
        "\n[TIMER] One-shot delay: %u us\n",
        delay_us
    );

    old_level = p4_clic_get_level();

    if (p4_systimer_set_next_event(delta) !=
        P4_SYSTIMER_EVENT_OK) {

        p4_systimer_fatal("One-shot arm failed");
    }

    target = timer_oneshot_target;

    p4_systimer_wait_event();

    latency = (timer_last_tick - target) &
              P4_SYSTIMER_COUNTER_MASK;

    /* Initial ISR latency tolerance: 50 us */
    if (latency > 800ULL)
        p4_systimer_fatal("One-shot latency exceeded");

    if (p4_clic_get_level() != old_level)
        p4_systimer_fatal("One-shot MIL not restored");

    esp_rom_printf(
        "[TIMER] Received interrupts: %u\n",
        timer_irq_count
    );

    p4_systimer_print_counter(
        "[TIMER] Programmed target: ", target
    );

    p4_systimer_print_counter(
        "[TIMER] Captured counter:  ", timer_last_tick
    );

    esp_rom_printf(
        "[TIMER] Latency: %u ticks\n",
        (uint32_t)latency
    );

    esp_rom_printf(
        "[TIMER] Latency: %u ns (approx)\n",
        (uint32_t)((latency * 125ULL) / 2ULL)
    );

    esp_rom_printf("[TIMER] One-shot timing OK\n");
}

static void IRAM_ATTR
p4_systimer_test_reprogram(void)
{
    uint64_t old_target;
    uint64_t latency;

    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    if (p4_systimer_set_next_event(1600000ULL) !=
        P4_SYSTIMER_EVENT_OK) {

        p4_systimer_fatal("Initial arm failed");
    }

    old_target = timer_oneshot_target;

    if (p4_systimer_set_next_event(160000ULL) !=
        P4_SYSTIMER_EVENT_OK) {

        p4_systimer_fatal("Reprogramming failed");
    }

    p4_systimer_wait_event();

    latency =
        (timer_last_tick - timer_oneshot_target) &
        P4_SYSTIMER_COUNTER_MASK;

    if (latency > 800ULL)
        p4_systimer_fatal("Reprogram timing mismatch");

    /* Wait beyond the original deadline */
    __asm__ volatile (
        "csrsi mstatus, 8" ::: "memory"
    );

    p4_systimer_wait_ticks(1760000ULL);

    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    if (timer_irq_count != 1)
        p4_systimer_fatal("Old event was delivered");

    if (p4_mmio_read32(P4_SYSTIMER_INT_RAW) &
        P4_SYSTIMER_ALARM0) {

        p4_systimer_fatal("Unexpected old alarm");
    }

    p4_systimer_print_counter(
        "[TIMER] Original target: ", old_target
    );

    p4_systimer_print_counter(
        "[TIMER] New target:      ", timer_oneshot_target
    );

    esp_rom_printf(
        "[TIMER-10] Dynamic reprogramming OK\n"
    );
}

static void IRAM_ATTR
p4_systimer_test_cancel(void)
{
    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    if (p4_systimer_set_next_event(160000ULL) !=
        P4_SYSTIMER_EVENT_OK) {

        p4_systimer_fatal("Cancel test arm failed");
    }

    p4_systimer_cancel_event();

    __asm__ volatile (
        "csrsi mstatus, 8" ::: "memory"
    );

    /* Wait 20 ms for a cancelled 10 ms event */
    p4_systimer_wait_ticks(320000ULL);

    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    if (timer_irq_count != 0)
        p4_systimer_fatal("Cancelled event delivered");

    if (p4_mmio_read32(P4_SYSTIMER_INT_RAW) &
        P4_SYSTIMER_ALARM0) {

        p4_systimer_fatal("Cancelled alarm pending");
    }

    esp_rom_printf(
        "[TIMER-11] Event cancellation OK\n"
    );
}

static void IRAM_ATTR
p4_systimer_test_expired(void)
{
    uint64_t target;

    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    if (p4_systimer_set_next_event(0) !=
        P4_SYSTIMER_EVENT_INVAL) {

        p4_systimer_fatal("Zero delta accepted");
    }

    if (p4_systimer_set_next_event(
            P4_SYSTIMER_MAX_DELTA + 1ULL) !=
        P4_SYSTIMER_EVENT_INVAL) {

        p4_systimer_fatal("Invalid delta accepted");
    }

    target = (p4_systimer_read() - 1600ULL) &
             P4_SYSTIMER_COUNTER_MASK;

    if (p4_systimer_arm_absolute(target) !=
        P4_SYSTIMER_EVENT_EXPIRED) {

        p4_systimer_fatal("Expired deadline accepted");
    }

    esp_rom_printf(
        "[TIMER-13] Expired deadline rejected\n"
    );
}

void IRAM_ATTR p4_systimer_oneshot_test(void)
{
    esp_rom_printf(
        "\n[TIMER] Starting one-shot tests\n"
    );

    p4_systimer_test_delay(100U);

    esp_rom_printf(
        "[TIMER-09] Single interrupt OK\n"
    );

    p4_systimer_test_reprogram();

    p4_systimer_test_cancel();

    p4_systimer_test_delay(1000U);
    p4_systimer_test_delay(10000U);
    p4_systimer_test_delay(100000U);

    esp_rom_printf(
        "[TIMER-12] Variable intervals OK\n"
    );

    p4_systimer_test_expired();

    p4_systimer_cancel_event();

    timer_irq_count = 0;

    __asm__ volatile (
        "csrsi mstatus, 8" ::: "memory"
    );

    p4_systimer_wait_ticks(3200000ULL);

    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory"
    );

    if (timer_irq_count != 0 ||
        p4_clic_is_pending(P4_SYSTIMER_TARGET0_IRQ) ||
        (p4_mmio_read32(P4_SYSTIMER_INT_RAW) &
         P4_SYSTIMER_ALARM0)) {

        p4_systimer_fatal("Spurious timer interrupt");
    }

    esp_rom_printf(
        "[TIMER-14] No spurious interrupts\n"
    );

    esp_rom_printf("[TIMER] ONESHOT SUCCESS\n");
}

/*
 * P4Linux continuous periodic diagnostic interface.
 *
 * Single-core operation.
 * Interrupt delivery is controlled by the caller.
 */

bool IRAM_ATTR p4_systimer_periodic_begin(uint32_t hz)
{
    uint32_t flags;
    uint32_t period;

    if (hz == 0 || hz > P4_SYSTIMER_FREQ)
        return false;

    if ((P4_SYSTIMER_FREQ % hz) != 0)
        return false;

    period = P4_SYSTIMER_FREQ / hz;

    if (period == 0 ||
        period > P4_SYSTIMER_PERIOD_MASK)
        return false;

    flags = p4_systimer_irq_save();

    p4_systimer_stop();

    timer_irq_count = 0;
    timer_irq_goal = UINT32_MAX;
    timer_irq_mcause = 0;
    timer_irq_level = 0;

    timer_first_tick = 0;
    timer_last_tick = 0;

    p4_systimer_start_periodic(hz);

    p4_systimer_irq_restore(flags);

    return true;
}

void IRAM_ATTR p4_systimer_periodic_end(void)
{
    uint32_t flags;

    flags = p4_systimer_irq_save();

    p4_systimer_stop();

    p4_systimer_irq_restore(flags);
}

uint32_t IRAM_ATTR p4_systimer_periodic_count(void)
{
    return timer_irq_count;
}

static void IRAM_ATTR p4_systimer_dump_state(
    const char *label)
{
    uint32_t mstatus;
    uint32_t mcause;
    uint32_t mintstatus;
    uint32_t irq = P4_SYSTIMER_TARGET0_IRQ;

    __asm__ volatile ("csrr %0, mstatus"
                      : "=r"(mstatus));

    __asm__ volatile ("csrr %0, mcause"
                      : "=r"(mcause));

    __asm__ volatile ("csrr %0, 0x346"
                      : "=r"(mintstatus));

    esp_rom_printf("\n[REARM] %s\n", label);

    esp_rom_printf(
        "  CONF        = 0x%08x\n",
        p4_mmio_read32(P4_SYSTIMER_CONF));

    esp_rom_printf(
        "  TARGET_CONF = 0x%08x\n",
        p4_mmio_read32(P4_SYSTIMER_TARGET0_CONF));

    esp_rom_printf(
        "  TARGET_HI   = 0x%08x\n",
        p4_mmio_read32(P4_SYSTIMER_TARGET0_HI));

    esp_rom_printf(
        "  TARGET_LO   = 0x%08x\n",
        p4_mmio_read32(P4_SYSTIMER_TARGET0_LO));

    esp_rom_printf(
        "  INT_ENA     = 0x%08x\n",
        p4_mmio_read32(P4_SYSTIMER_INT_ENA));

    esp_rom_printf(
        "  INT_RAW     = 0x%08x\n",
        p4_mmio_read32(P4_SYSTIMER_INT_RAW));

    esp_rom_printf(
        "  INT_ST      = 0x%08x\n",
        p4_mmio_read32(P4_SYSTIMER_INT_ST));

    esp_rom_printf(
        "  CLIC IP=%02x IE=%02x ATTR=%02x CTL=%02x\n",
        (unsigned)p4_mmio_read8(P4_CLIC_IP(irq)),
        (unsigned)p4_mmio_read8(P4_CLIC_IE(irq)),
        (unsigned)p4_mmio_read8(P4_CLIC_ATTR(irq)),
        (unsigned)p4_mmio_read8(P4_CLIC_CTL(irq)));

    esp_rom_printf(
        "  CLIC_THRESHOLD = 0x%08x\n",
        p4_mmio_read32(P4_CLIC_THRESHOLD));

    esp_rom_printf(
        "  MATRIX      = 0x%08x\n",
        p4_mmio_read32(
            P4_INT_MATRIX_REG(
                P4_SYSTIMER_TARGET0_SOURCE)));

    esp_rom_printf(
        "  mstatus     = 0x%08x\n", mstatus);

    esp_rom_printf(
        "  mcause      = 0x%08x\n", mcause);

    esp_rom_printf(
        "  mintstatus  = 0x%08x\n", mintstatus);

    esp_rom_printf(
        "  count=%u goal=%u\n",
        timer_irq_count,
        timer_irq_goal);
}

bool IRAM_ATTR p4_systimer_rearm_test(void)
{
    static const uint32_t frequencies[] = {
        100U, 250U, 500U, 1000U, 2000U
    };

    uint32_t failures = 0;
    uint32_t total_irqs = 0;
    uint32_t completed = 0;
    uint32_t min_irqs = UINT32_MAX;
    uint32_t max_irqs = 0;

    const uint32_t rounds = 1000U;
    const uint32_t expected = 10U;

    __asm__ volatile (
        "csrci mstatus, 8" ::: "memory");

    esp_rom_printf(
        "\n[REARM-STRESS] Starting %u rounds\n",
        rounds);

    uint64_t test_start = p4_systimer_read();

    for (uint32_t round = 0; round < rounds; round++) {

        uint32_t hz = frequencies[round % 5U];
        uint32_t received;

        if (!p4_systimer_periodic_begin(hz)) {
            failures++;
            esp_rom_printf(
                "[REARM-STRESS] BEGIN FAILED round=%u\n",
                round + 1U);
            break;
        }

        uint64_t start = p4_systimer_read();

        __asm__ volatile (
            "csrsi mstatus, 8" ::: "memory");

        while (timer_irq_count < expected) {

            uint64_t elapsed =
                (p4_systimer_read_atomic() - start) &
                P4_SYSTIMER_COUNTER_MASK;

            if (elapsed >= P4_SYSTIMER_FREQ)
                break;
        }

        __asm__ volatile (
            "csrci mstatus, 8" ::: "memory");

        received = timer_irq_count;

        p4_systimer_periodic_end();

        completed++;
        total_irqs += received;

        if (received < min_irqs)
            min_irqs = received;

        if (received > max_irqs)
            max_irqs = received;

        if (received != expected) {
            failures++;

            esp_rom_printf(
                "[REARM-STRESS] FAIL "
                "round=%u hz=%u received=%u expected=%u\n",
                round + 1U, hz, received, expected);

            p4_systimer_dump_state("STRESS FAILURE");

            break;
        }
    }

    uint64_t elapsed =
        (p4_systimer_read() - test_start) &
        P4_SYSTIMER_COUNTER_MASK;

    esp_rom_printf(
        "[REARM-STRESS] Completed=%u/%u\n",
        completed, rounds);

    esp_rom_printf(
        "[REARM-STRESS] IRQ total=%u expected=%u\n",
        total_irqs, rounds * expected);

    esp_rom_printf(
        "[REARM-STRESS] IRQ min=%u max=%u\n",
        completed ? min_irqs : 0U, max_irqs);

    esp_rom_printf(
        "[REARM-STRESS] Elapsed ticks=0x%08x%08x\n",
        (uint32_t)(elapsed >> 32),
        (uint32_t)elapsed);

    esp_rom_printf(
        "[REARM-STRESS] Failures=%u\n",
        failures);

    bool success =
        failures == 0 &&
        completed == rounds &&
        total_irqs == rounds * expected;

    esp_rom_printf(
        "[REARM-STRESS] %s\n",
        success ? "PASS" : "FAIL");

    return success;
}
