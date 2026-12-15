/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef P4_LP_OBSERVER_PROTOCOL_H
#define P4_LP_OBSERVER_PROTOCOL_H

#include <stdint.h>

#define P4_LP_READY UINT32_C(0x50345244)
#define P4_LP_READING UINT32_C(0x50345252)
#define P4_LP_COMMITTED UINT32_C(0x50344F4B)
#define P4_LP_TIMEOUT UINT32_C(0x5034544F)
#define P4_LP_FAULT UINT32_C(0x50344641)

_Static_assert(sizeof(uintptr_t) == sizeof(uint32_t), "Observer requires RV32");

static inline void p4_lp_fence(void)
{
    __asm__ volatile("fence iorw, iorw" ::: "memory");
}

static inline uint32_t p4_lp_check(uint32_t request, uint32_t pc,
                                   uint32_t sp, uint32_t exception_pc,
                                   uint32_t recorder_hash)
{
    return request ^ pc ^ sp ^ exception_pc ^ recorder_hash ^ P4_LP_COMMITTED;
}

#endif
