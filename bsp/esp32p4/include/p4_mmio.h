#ifndef P4_MMIO_H
#define P4_MMIO_H

#include <stdint.h>

static inline uint32_t p4_mmio_read32(uintptr_t addr)
{
    return *(volatile uint32_t *)addr;
}

static inline void p4_mmio_write32(uintptr_t addr,
                                  uint32_t value)
{
    *(volatile uint32_t *)addr = value;
}

static inline uint8_t p4_mmio_read8(uintptr_t addr)
{
    return *(volatile uint8_t *)addr;
}

static inline void p4_mmio_write8(uintptr_t addr,
                                 uint8_t value)
{
    *(volatile uint8_t *)addr = value;
}

static inline void p4_mmio_fence(void)
{
    __asm__ volatile("fence iorw, iorw" ::: "memory");
}

#endif

