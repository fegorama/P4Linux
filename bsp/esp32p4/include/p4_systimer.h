#ifndef P4_SYSTIMER_H
#define P4_SYSTIMER_H

#include <stdint.h>
#include <stdbool.h>

#define P4_SYSTIMER_BASE       0x500E2000UL
#define P4_SYSTIMER_FREQ       16000000UL

#define P4_SYSTIMER_CONF       (P4_SYSTIMER_BASE + 0x00)
#define P4_SYSTIMER_UNIT0_OP   (P4_SYSTIMER_BASE + 0x04)

#define P4_SYSTIMER_TARGET0_HI (P4_SYSTIMER_BASE + 0x1C)
#define P4_SYSTIMER_TARGET0_LO (P4_SYSTIMER_BASE + 0x20)

#define P4_SYSTIMER_TARGET0_CONF \
    (P4_SYSTIMER_BASE + 0x34)

#define P4_SYSTIMER_VALUE_HI   (P4_SYSTIMER_BASE + 0x40)
#define P4_SYSTIMER_VALUE_LO   (P4_SYSTIMER_BASE + 0x44)

#define P4_SYSTIMER_COMP0_LOAD (P4_SYSTIMER_BASE + 0x50)

#define P4_SYSTIMER_INT_ENA    (P4_SYSTIMER_BASE + 0x64)
#define P4_SYSTIMER_INT_RAW    (P4_SYSTIMER_BASE + 0x68)
#define P4_SYSTIMER_INT_CLR    (P4_SYSTIMER_BASE + 0x6C)
#define P4_SYSTIMER_INT_ST     (P4_SYSTIMER_BASE + 0x70)

/* Configuration */

#define P4_SYSTIMER_CLK_EN      (1UL << 31)
#define P4_SYSTIMER_UNIT0_EN    (1UL << 30)
#define P4_SYSTIMER_TARGET0_EN  (1UL << 24)

#define P4_SYSTIMER_CORE0_STALL (1UL << 28)
#define P4_SYSTIMER_CORE1_STALL (1UL << 27)

/* Counter snapshot */

#define P4_SYSTIMER_UPDATE      (1UL << 30)
#define P4_SYSTIMER_VALID       (1UL << 29)
#define P4_SYSTIMER_HIGH_MASK   0xFFFFFUL

/* Alarm configuration */

#define P4_SYSTIMER_PERIOD_MODE (1UL << 30)
#define P4_SYSTIMER_UNIT_SEL    (1UL << 31)
#define P4_SYSTIMER_PERIOD_MASK 0x03FFFFFFUL

#define P4_SYSTIMER_ALARM0      1UL

#define P4_SYSTIMER_COUNTER_MASK \
    ((1ULL << 52) - 1ULL)

/* Hardware interrupt configuration */

#define P4_SYSTIMER_TARGET0_SOURCE   53U
#define P4_SYSTIMER_TARGET0_IRQ      27U
#define P4_SYSTIMER_IRQ_PRIORITY     3U

/* Clock control masks */

#define P4_SYSTIMER_APB_CLK_MASK     (1UL << 23)
#define P4_SYSTIMER_CLK_SRC_MASK     (1UL << 29)
#define P4_SYSTIMER_CLK_GATE_MASK    (1UL << 30)
#define P4_SYSTIMER_RESET_MASK       (1UL << 5)

/* Test configuration */

#define P4_SYSTIMER_TEST_HZ_LOW      10U
#define P4_SYSTIMER_TEST_HZ_HIGH     100U

#define P4_SYSTIMER_TIMEOUT          10000000U

/* Public API */

void p4_systimer_init(void);
uint64_t p4_systimer_read(void);
void p4_systimer_test(void);

/* HP system clock controller */

#define P4_HP_CLKRST_BASE       0x500E6000UL

#define P4_HP_SOC_CLK_CTRL2     \
    (P4_HP_CLKRST_BASE + 0x1C)

#define P4_HP_PERI_CLK_CTRL21   \
    (P4_HP_CLKRST_BASE + 0x98)

#define P4_HP_RST_EN1           \
    (P4_HP_CLKRST_BASE + 0xC4)

/* Periodic interrupt interface */

void p4_systimer_irq_init(void);
void p4_systimer_irq_test(void);

bool p4_systimer_irq_handler(uint32_t mcause);

/* One-shot clockevent interface */

#define P4_SYSTIMER_MIN_DELTA    160ULL
#define P4_SYSTIMER_MAX_DELTA    ((1ULL << 51) - 1ULL)

#define P4_SYSTIMER_EVENT_OK       0
#define P4_SYSTIMER_EVENT_INVAL   -22
#define P4_SYSTIMER_EVENT_EXPIRED -62

int p4_systimer_set_next_event(uint64_t delta);
void p4_systimer_cancel_event(void);
void p4_systimer_oneshot_test(void);

/* Continuous periodic diagnostic interface */

bool p4_systimer_periodic_begin(uint32_t hz);

void p4_systimer_periodic_end(void);

uint32_t p4_systimer_periodic_count(void);

bool p4_systimer_rearm_test(void);

#endif

