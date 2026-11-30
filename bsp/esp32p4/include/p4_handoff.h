#ifndef P4_HANDOFF_H
#define P4_HANDOFF_H

#include <stdbool.h>
#include <stdint.h>

#define P4_HANDOFF_KERNEL_ADDR 0x48000000U
#define P4_HANDOFF_DTB_ADDR    0x48800000U
#define P4_HANDOFF_HART_ID     0U

bool p4_handoff_prepare(void);
bool p4_handoff_validate(void);

void p4_handoff_enter(
    uint32_t hartid,
    uintptr_t dtb,
    uintptr_t entry
) __attribute__((noreturn));

#endif

