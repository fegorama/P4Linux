/*
 * P4Linux - ESP32-P4 atomic instruction diagnostics.
 *
 * Single-core, machine-mode, bare-metal tests.
 */

#include <stdint.h>
#include <stdbool.h>

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_psram.h"
#include "esp_private/esp_psram_extram.h"
#include "soc/cache_reg.h"

#include "p4_atomic.h"
#include "p4_mmio.h"
#include "p4_systimer.h"

extern uint32_t p4_atomic_ecall_lrsc(
    volatile uint32_t *addr,
    uint32_t value,
    uint32_t *previous);


DRAM_ATTR
static volatile uint32_t dram_word
    __attribute__((aligned(P4_ATOMIC_ALIGNMENT)));

EXT_RAM_BSS_ATTR
static volatile uint32_t psram_word
    __attribute__((aligned(P4_ATOMIC_ALIGNMENT)));

static inline void atomic_fence(void)
{
    __asm__ volatile("fence rw, rw" ::: "memory");
}

static inline uint32_t atomic_lr(
    volatile uint32_t *addr)
{
    uint32_t value;

    __asm__ volatile(
        "lr.w.aq %0, (%1)"
        : "=r"(value)
        : "r"(addr)
        : "memory"
    );

    return value;
}

static inline uint32_t atomic_lrsc(
    volatile uint32_t *addr,
    uint32_t value,
    uint32_t *previous)
{
    uint32_t old;
    uint32_t status;

    __asm__ volatile(
        "lr.w.aq %0, (%2)\n"
        "sc.w.rl %1, %3, (%2)\n"
        : "=&r"(old), "=&r"(status)
        : "r"(addr), "r"(value)
        : "memory"
    );

    *previous = old;

    return status;
}

#define DEFINE_AMO(name, instruction)                \
static inline uint32_t name(                         \
    volatile uint32_t *addr, uint32_t value)          \
{                                                    \
    uint32_t old;                                    \
                                                     \
    __asm__ volatile(                                \
        instruction ".aqrl %0, %2, (%1)"             \
        : "=r"(old)                                  \
        : "r"(addr), "r"(value)                       \
        : "memory"                                   \
    );                                               \
                                                     \
    return old;                                      \
}

DEFINE_AMO(atomic_swap, "amoswap.w")
DEFINE_AMO(atomic_add,  "amoadd.w")
DEFINE_AMO(atomic_and,  "amoand.w")
DEFINE_AMO(atomic_or,   "amoor.w")
DEFINE_AMO(atomic_xor,  "amoxor.w")

static bool atomic_check(
    const char *test,
    uint32_t actual,
    uint32_t expected)
{
    if (actual != expected) {
        esp_rom_printf(
            "[%s] FAIL actual=0x%08x expected=0x%08x\n",
            test, actual, expected
        );

        return false;
    }

    return true;
}


typedef struct {
    uint32_t operations;
    uint64_t sc_failures;
    uint32_t max_retries;
    uint32_t error;
    uint32_t error_iteration;
    uint32_t error_observed;
} atomic_stats_t;

static bool atomic_cas_stress(
    volatile uint32_t *addr,
    atomic_stats_t *stats)
{
    *addr = 0;
    atomic_fence();

    for (uint32_t i = 0;
         i < P4_ATOMIC_ITERATIONS;
         i++) {

        uint32_t retries = 0;
        uint32_t old;
        uint32_t status;
        uint32_t mismatch;

        do {
            __asm__ volatile(
                "li %2, 0\n"
                "lr.w.aq %0, (%3)\n"
                "bne %0, %4, 1f\n"
                "sc.w.rl %1, %5, (%3)\n"
                "j 2f\n"
                "1:\n"
                "li %2, 1\n"
                "li %1, 1\n"
                "2:\n"
                : "=&r"(old),
                  "=&r"(status),
                  "=&r"(mismatch)
                : "r"(addr),
                  "r"(i),
                  "r"(i + 1U)
                : "memory"
            );

            if (mismatch) {
                stats->error = 1U;
                stats->error_iteration = i;
                stats->error_observed = old;
                return false;
            }

            if (status != 0) {
                stats->sc_failures++;
                retries++;

                if (retries > stats->max_retries)
                    stats->max_retries = retries;

                if (retries >= P4_ATOMIC_MAX_RETRIES) {
                    stats->error = 2U;
                    stats->error_iteration = i;
                    stats->error_observed = status;
                    return false;
                }
            }

        } while (status != 0);

        stats->operations++;
    }

    atomic_fence();

    if (*addr != P4_ATOMIC_ITERATIONS) {
        stats->error = 3U;
        stats->error_iteration = P4_ATOMIC_ITERATIONS;
        stats->error_observed = *addr;
        return false;
    }

    return true;
}

static void atomic_print_stats(
    const char *test,
    const atomic_stats_t *stats)
{
    esp_rom_printf(
        "[%s] operations=%u max_retries=%u\n",
        test,
        stats->operations,
        stats->max_retries
    );

    esp_rom_printf(
        "[%s] sc_failures_hi=0x%08x "
        "sc_failures_lo=0x%08x\n",
        test,
        (uint32_t)(stats->sc_failures >> 32),
        (uint32_t)stats->sc_failures
    );

    esp_rom_printf(
        "[%s] error=%u iteration=%u observed=0x%08x\n",
        test,
        stats->error,
        stats->error_iteration,
        stats->error_observed
    );
}

static bool atomic_test_region(
    const char *name,
    volatile uint32_t *addr)
{
    uint32_t old;
    uint32_t status;

    esp_rom_printf(
        "\n[ATOMIC] Region=%s address=0x%08x\n",
        name, (uint32_t)(uintptr_t)addr
    );

    esp_rom_printf("[ATOMIC02] START RW\n");

    *addr = 0x12345678U;
    atomic_fence();

    if (!atomic_check("ATOMIC02", *addr, 0x12345678U))
        return false;

    esp_rom_printf("[ATOMIC02] PASS\n");

    esp_rom_printf("[ATOMIC03] START LR.W\n");

    old = atomic_lr(addr);

    if (!atomic_check("ATOMIC03", old, 0x12345678U))
        return false;

    esp_rom_printf("[ATOMIC03] PASS\n");

    esp_rom_printf("[ATOMIC04] START LR/SC\n");

    status = atomic_lrsc(addr, 0x87654321U, &old);

    esp_rom_printf(
        "[ATOMIC04] old=0x%08x sc=%u new=0x%08x\n",
        old, status, *addr
    );

    if (status != 0 ||
        old != 0x12345678U ||
        *addr != 0x87654321U)
        return false;

    esp_rom_printf("[ATOMIC04] PASS\n");

    esp_rom_printf("[ATOMIC05] START AMOSWAP.W\n");

    old = atomic_swap(addr, 10U);

    if (old != 0x87654321U || *addr != 10U)
        return false;

    esp_rom_printf("[ATOMIC05] PASS\n");

    esp_rom_printf("[ATOMIC06] START AMOADD.W\n");

    old = atomic_add(addr, 5U);

    if (old != 10U || *addr != 15U)
        return false;

    esp_rom_printf("[ATOMIC06] PASS\n");

    esp_rom_printf("[ATOMIC07] START AMOAND.W\n");

    old = atomic_and(addr, 6U);

    if (old != 15U || *addr != 6U)
        return false;

    esp_rom_printf("[ATOMIC07] PASS\n");

    esp_rom_printf("[ATOMIC08] START AMOOR.W\n");

    old = atomic_or(addr, 8U);

    if (old != 6U || *addr != 14U)
        return false;

    esp_rom_printf("[ATOMIC08] PASS\n");

    esp_rom_printf("[ATOMIC09] START AMOXOR.W\n");

    old = atomic_xor(addr, 3U);

    if (old != 14U || *addr != 13U)
        return false;

    esp_rom_printf("[ATOMIC09] PASS\n");

    esp_rom_printf("[ATOMIC10] START CAS STRESS\n");

    atomic_stats_t stats = {0};

    bool cas_ok = atomic_cas_stress(addr, &stats);

    atomic_print_stats("ATOMIC10", &stats);

    if (!cas_ok)
        return false;

    esp_rom_printf("[ATOMIC10] PASS\n");

    esp_rom_printf("[ATOMIC] %s SUCCESS\n", name);

    return true;
}


static bool atomic_reservation_test(
    const char *name,
    volatile uint32_t *addr);

bool IRAM_ATTR p4_atomic_test(void)
{
    uint32_t conf;
    uint32_t mstatus;
    uint32_t hartid;
    uint32_t current_sp;

    __asm__ volatile(
        "mv %0, sp" : "=r"(current_sp)
    );

    esp_rom_printf(
        "[ATOMIC] SP=0x%08x\n",
        current_sp
    );


    __asm__ volatile(
        "csrr %0, mstatus" : "=r"(mstatus)
    );

    __asm__ volatile(
        "csrr %0, mhartid" : "=r"(hartid)
    );

    esp_rom_printf("\n[ATOMIC] Starting diagnostics\n");

    esp_rom_printf(
        "[ATOMIC] hartid=%u mstatus=0x%08x\n",
        hartid, mstatus
    );

    if (hartid != 0 || (mstatus & 8U))
        return false;

    conf = p4_mmio_read32(
        CACHE_L1_CACHE_ATOMIC_CONF_REG
    );

    esp_rom_printf(
        "[ATOMIC01] CACHE_ATOMIC_CONF=0x%08x\n",
        conf
    );

    esp_rom_printf(
        "[ATOMIC01] L1_DCACHE_ATOMIC_EN=%u\n",
        !!(conf & CACHE_L1_DCACHE_ATOMIC_EN)
    );

    if (esp_psram_check_ptr_addr(
            (const void *)&dram_word))
        return false;

    if (!esp_psram_check_ptr_addr(
            (const void *)&psram_word))
        return false;

    if (!atomic_test_region("DRAM", &dram_word))
        return false;

    if (!atomic_test_region("PSRAM", &psram_word))
        return false;


    if (!atomic_reservation_test("DRAM", &dram_word))
        return false;

    if (!atomic_reservation_test("PSRAM", &psram_word))
        return false;

    esp_rom_printf("\n[ATOMIC] ALL TESTS PASSED\n");

    return true;
}

/*
 * Reservation semantics diagnostics.
 *
 * Single hart, machine mode, interrupts disabled.
 */

static bool atomic_reservation_test(
    const char *name,
    volatile uint32_t *addr)
{
    uint32_t old;
    uint32_t status;
    uint32_t first;
    uint32_t second;

    esp_rom_printf(
        "\n[ATOMIC] Reservation tests: %s\n",
        name
    );

    /*
     * ATOMIC11:
     * SC without an active reservation.
     */

    esp_rom_printf("[ATOMIC11] START\n");

    __asm__ volatile(
        "sc.w zero, zero, (%0)"
        :
        : "r"(addr)
        : "memory"
    );

    *addr = 10U;
    atomic_fence();

    __asm__ volatile(
        "sc.w.rl %0, %2, (%1)\n"
        : "=&r"(status)
        : "r"(addr), "r"(20U)
        : "memory"
    );

    esp_rom_printf(
        "[ATOMIC11] sc=%u value=%u\n",
        status, *addr
    );

    if (status == 0 || *addr != 10U)
        return false;

    esp_rom_printf("[ATOMIC11] PASS\n");

    /*
     * ATOMIC12:
     * Every SC invalidates the reservation.
     */

    esp_rom_printf("[ATOMIC12] START\n");

    *addr = 100U;
    atomic_fence();

    __asm__ volatile(
        "lr.w.aq %0, (%3)\n"
        "sc.w.rl %1, %4, (%3)\n"
        "sc.w.rl %2, %5, (%3)\n"
        : "=&r"(old),
          "=&r"(first),
          "=&r"(second)
        : "r"(addr),
          "r"(200U),
          "r"(300U)
        : "memory"
    );

    esp_rom_printf(
        "[ATOMIC12] old=%u sc1=%u sc2=%u value=%u\n",
        old, first, second, *addr
    );

    if (old != 100U || second == 0)
        return false;

    if (*addr != (first == 0 ? 200U : 100U))
        return false;

    esp_rom_printf("[ATOMIC12] PASS\n");

    /*
     * ATOMIC13:
     * Ordinary store by the same hart between LR and SC.
     *
     * Reservation invalidation is implementation dependent.
     */

    esp_rom_printf("[ATOMIC13] START\n");

    *addr = 1000U;
    atomic_fence();

    __asm__ volatile(
        "lr.w.aq %0, (%2)\n"
        "sw %3, 0(%2)\n"
        "sc.w.rl %1, %4, (%2)\n"
        : "=&r"(old), "=&r"(status)
        : "r"(addr),
          "r"(2000U),
          "r"(3000U)
        : "memory"
    );

    esp_rom_printf(
        "[ATOMIC13] old=%u sc=%u value=%u\n",
        old, status, *addr
    );

    if (old != 1000U)
        return false;

    if (*addr != (status == 0 ? 3000U : 2000U))
        return false;

    esp_rom_printf(
        "[ATOMIC13] Reservation %s\n",
        status == 0 ? "preserved" : "invalidated"
    );

    esp_rom_printf("[ATOMIC13] PASS\n");

    /*
     * ATOMIC14:
     * Reservation across ECALL and MRET.
     */

    esp_rom_printf("[ATOMIC14] START\n");

    *addr = 4000U;
    atomic_fence();

    status = p4_atomic_ecall_lrsc(
        addr, 5000U, &old
    );

    atomic_fence();

    esp_rom_printf(
        "[ATOMIC14] old=%u sc=%u value=%u\n",
        old, status, *addr
    );

    if (old != 4000U)
        return false;

    if (*addr != (status == 0 ? 5000U : 4000U))
        return false;

    esp_rom_printf(
        "[ATOMIC14] Reservation %s\n",
        status == 0 ? "preserved" : "invalidated"
    );

    esp_rom_printf("[ATOMIC14] PASS\n");


    return true;
}


/*
 * ATOMIC15: reservation across a hardware interrupt.
 *
 * Requires initialized CLIC and SYSTIMER.
 * Caller must have MIE disabled.
 */

static bool IRAM_ATTR atomic_irq_test_region(
    const char *name,
    volatile uint32_t *addr)
{
    uint32_t old;
    uint32_t status;
    uint32_t mstatus;
    uint32_t timeout;
    uint32_t irq_count;
    uint32_t delay = 1024U;
    int result;

    esp_rom_printf(
        "\n[ATOMIC15] START region=%s\n",
        name
    );

    __asm__ volatile(
        "csrr %0, mstatus" : "=r"(mstatus)
    );

    if (mstatus & 8U)
        return false;

    *addr = 6000U;
    atomic_fence();

    /*
     * Schedule a one-shot interrupt in 1 ms.
     */

    result = p4_systimer_set_next_event(
        P4_SYSTIMER_FREQ / 1000U
    );

    if (result != P4_SYSTIMER_EVENT_OK) {
        p4_systimer_cancel_event();
        return false;
    }

    /*
     * Wait for the interrupt to become pending
     * while global interrupt delivery is disabled.
     */

    timeout = P4_SYSTIMER_TIMEOUT;

    while (!(p4_mmio_read32(P4_SYSTIMER_INT_RAW) &
             P4_SYSTIMER_ALARM0)) {

        if (--timeout == 0) {
            p4_systimer_cancel_event();

            esp_rom_printf(
                "[ATOMIC15] IRQ pending timeout\n"
            );

            return false;
        }
    }

    /*
     * Establish the reservation before enabling
     * interrupt delivery.
     *
     * The bounded delay provides an opportunity
     * for the pending interrupt to be serviced.
     */

    __asm__ volatile(
        "lr.w.aq %0, (%3)\n"
        "csrsi mstatus, 8\n"

        "1:\n"
        "addi %2, %2, -1\n"
        "bnez %2, 1b\n"

        "csrci mstatus, 8\n"
        "sc.w.rl %1, %4, (%3)\n"

        : "=&r"(old),
          "=&r"(status),
          "+&r"(delay)

        : "r"(addr),
          "r"(7000U)

        : "memory"
    );

    irq_count = p4_systimer_periodic_count();

    p4_systimer_cancel_event();

    atomic_fence();

    esp_rom_printf(
        "[ATOMIC15] old=%u sc=%u value=%u irq=%u\n",
        old, status, *addr, irq_count
    );

    if (irq_count != 1U)
        return false;

    if (old != 6000U)
        return false;

    if (*addr != (status == 0 ? 7000U : 6000U))
        return false;

    esp_rom_printf(
        "[ATOMIC15] Reservation %s\n",
        status == 0 ? "preserved" : "invalidated"
    );

    esp_rom_printf("[ATOMIC15] PASS\n");

    return true;
}

bool IRAM_ATTR p4_atomic_irq_test(void)
{
    if (!atomic_irq_test_region("DRAM", &dram_word))
        return false;

    if (!atomic_irq_test_region("PSRAM", &psram_word))
        return false;

    esp_rom_printf(
        "\n[ATOMIC] IRQ reservation tests PASSED\n"
    );

    return true;
}

#define P4_ATOMIC_MIN_IRQS    100U
#define P4_ATOMIC_MAX_BLOCKS  256U

/*
 * ATOMIC16/17:
 * CAS stress under periodic hardware interrupts.
 */

static bool IRAM_ATTR atomic_periodic_stress(
    const char *test,
    const char *region,
    volatile uint32_t *addr,
    uint32_t hz)
{
    uint32_t mstatus;
    uint32_t blocks = 0;
    uint32_t irq_count = 0;
    uint32_t mil_before;
    uint32_t mil_after;
    uint64_t start;
    uint64_t elapsed;
    bool ok = true;
    atomic_stats_t stats = {0};

    __asm__ volatile(
        "csrr %0, mstatus" : "=r"(mstatus)
    );

    if (mstatus & 8U)
        return false;

    __asm__ volatile(
        "csrr %0, 0x346" : "=r"(mil_before)
    );

    esp_rom_printf(
        "\n[%s] START region=%s hz=%u\n",
        test, region, hz
    );

    start = p4_systimer_read();

    if (!p4_systimer_periodic_begin(hz))
        return false;

    /*
     * Enable interrupt delivery.
     */

    __asm__ volatile(
        "csrsi mstatus, 8" ::: "memory"
    );

    do {
        if (!atomic_cas_stress(addr, &stats)) {
            ok = false;
            break;
        }

        blocks++;

        irq_count = p4_systimer_periodic_count();

    } while (irq_count < P4_ATOMIC_MIN_IRQS &&
             blocks < P4_ATOMIC_MAX_BLOCKS);

    /*
     * Disable delivery before stopping the timer
     * and accessing shared snapshot registers.
     */

    __asm__ volatile(
        "csrci mstatus, 8" ::: "memory"
    );

    p4_systimer_periodic_end();

    irq_count = p4_systimer_periodic_count();

    elapsed = (p4_systimer_read() - start) &
              P4_SYSTIMER_COUNTER_MASK;

    __asm__ volatile(
        "csrr %0, 0x346" : "=r"(mil_after)
    );

    __asm__ volatile(
        "csrr %0, mstatus" : "=r"(mstatus)
    );

    atomic_fence();

    esp_rom_printf(
        "[%s] blocks=%u operations=%u irq=%u\n",
        test,
        blocks,
        stats.operations,
        irq_count
    );

    esp_rom_printf(
        "[%s] elapsed_ms=%u final=%u\n",
        test,
        (uint32_t)(elapsed /
                   (P4_SYSTIMER_FREQ / 1000U)),
        *addr
    );

    esp_rom_printf(
        "[%s] mintstatus_before=0x%08x "
        "mintstatus_after=0x%08x MIE=%u\n",
        test,
        mil_before,
        mil_after,
        !!(mstatus & 8U)
    );

    atomic_print_stats(test, &stats);

    if (!ok ||
        stats.error != 0 ||
        stats.operations != blocks * P4_ATOMIC_ITERATIONS ||
        irq_count < P4_ATOMIC_MIN_IRQS ||
        *addr != P4_ATOMIC_ITERATIONS ||
        mil_before != mil_after ||
        (mstatus & 8U)) {

        esp_rom_printf("[%s] FAIL\n", test);
        return false;
    }

    esp_rom_printf("[%s] PASS\n", test);

    return true;
}

bool IRAM_ATTR p4_atomic_periodic_test(void)
{
    if (!atomic_periodic_stress(
            "ATOMIC16", "PSRAM",
            &psram_word, 250U))
        return false;

    if (!atomic_periodic_stress(
            "ATOMIC16", "DRAM",
            &dram_word, 250U))
        return false;

    if (!atomic_periodic_stress(
            "ATOMIC17", "DRAM",
            &dram_word, 1000U))
        return false;

    if (!atomic_periodic_stress(
            "ATOMIC17", "PSRAM",
            &psram_word, 1000U))
        return false;

    esp_rom_printf(
        "\n[ATOMIC] PERIODIC STRESS PASSED\n"
    );

    return true;
}
