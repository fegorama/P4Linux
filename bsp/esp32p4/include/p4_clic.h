#ifndef P4_CLIC_H
#define P4_CLIC_H

#include <stdint.h>
#include <stdbool.h>

/* CLIC hardware configuration */

#define P4_CLIC_BASE          0x20800000UL
#define P4_CLIC_CTRL_BASE     0x20801000UL

#define P4_CLIC_CONFIG        (P4_CLIC_BASE + 0x00)
#define P4_CLIC_INFO          (P4_CLIC_BASE + 0x04)
#define P4_CLIC_THRESHOLD     (P4_CLIC_BASE + 0x08)

#define P4_CLIC_IRQ_COUNT     48U
#define P4_CLIC_EXT_OFFSET    16U
#define P4_CLIC_EXT_COUNT     32U
#define P4_CLIC_NLBITS        3U
#define P4_CLIC_MAX_PRIORITY  7U

/* Configuration fields */

#define P4_CLIC_NLBITS_SHIFT  1U
#define P4_CLIC_NLBITS_MASK   (0xFU << 1)

#define P4_CLIC_INFO_IRQ_MASK 0x1FFFU
#define P4_CLIC_INFO_CTL_SHIFT 21U
#define P4_CLIC_INFO_CTL_MASK  0xFU

/* Individual interrupt registers */

#define P4_CLIC_IP(n) \
    (P4_CLIC_CTRL_BASE + ((n) * 4U))

#define P4_CLIC_IE(n) \
    (P4_CLIC_CTRL_BASE + ((n) * 4U) + 1U)

#define P4_CLIC_ATTR(n) \
    (P4_CLIC_CTRL_BASE + ((n) * 4U) + 2U)

#define P4_CLIC_CTL(n) \
    (P4_CLIC_CTRL_BASE + ((n) * 4U) + 3U)

/* Interrupt attributes */

#define P4_CLIC_ATTR_SHV      (1U << 0)
#define P4_CLIC_ATTR_TRIG_MASK (3U << 1)

#define P4_CLIC_TRIG_LEVEL    (0U << 1)
#define P4_CLIC_TRIG_RISING   (1U << 1)
#define P4_CLIC_TRIG_FALLING  (3U << 1)

#define P4_CLIC_ENABLE        1U
#define P4_CLIC_PENDING       1U

/* Priority encoding */

#define P4_CLIC_PRIORITY_SHIFT 5U

#define P4_CLIC_ENCODE_LEVEL(n) \
    ((((n) & 7U) << 5) | 0x1FU)

/* ESP32-P4 specific CSRs */

#define P4_CSR_MTVT          0x307
#define P4_CSR_MINTSTATUS    0x346

#define P4_CLIC_MIL_SHIFT    24U
#define P4_CLIC_MIL_MASK     0xFFU

#define P4_MCAUSE_CODE_MASK  0x00000FFFUL

/* Interrupt matrix */

#define P4_INT_MATRIX_CPU0   0x500D6000UL
#define P4_INT_MATRIX_CPU1   0x500D6800UL

#define P4_INT_MATRIX_REG(src) \
    (P4_INT_MATRIX_CPU0 + ((src) * 4U))

#define P4_INT_MATRIX_MASK   0x3FU

/* Software interrupt */

#define P4_SW_INTR0_REG      0x500E5010UL

/* Public BSP interface */

void p4_clic_init(void);
void p4_clic_test(void);

void p4_clic_enable(uint32_t irq);
void p4_clic_disable(uint32_t irq);

bool p4_clic_is_pending(uint32_t irq);

void p4_clic_set_priority(uint32_t irq,
                          uint32_t priority);

void p4_clic_set_threshold(uint32_t priority);

uint32_t p4_clic_get_level(void);

#define P4_SW_INTR0_SOURCE    79U
#define P4_SW_INTR0_IRQ       26U
#define P4_SW_INTR0_PRIORITY  3U

bool p4_clic_dispatch(uint32_t mcause);

extern const uint32_t p4_clic_vectors[];

#endif

