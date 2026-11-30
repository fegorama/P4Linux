#ifndef P4_USER_H
#define P4_USER_H

#define P4_USER_SYS_TEST      0x5030
#define P4_USER_SYS_EXIT      0x5031
#define P4_USER_SYS_ARM_TIMER 0x5032

#define P4_USER_MPP_MASK  0x00001800
#define P4_USER_MPP_M     0x00001800
#define P4_USER_MPIE      0x00000080
#define P4_USER_MIE       0x00000008
#define P4_USER_MPRV      0x00020000

#ifndef __ASSEMBLER__

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "p4_trap.h"

extern const uint8_t p4_user_payload_start[];
extern const uint8_t p4_user_payload_end[];

extern const uint8_t p4_user_ecall_test[];
extern const uint8_t p4_user_ecall_exit[];

/* PMP fault test labels */

extern const uint8_t p4_user_load_fault[];
extern const uint8_t p4_user_load_resume[];

extern const uint8_t p4_user_store_fault[];
extern const uint8_t p4_user_store_resume[];

extern const uint8_t p4_user_exec_resume[];

extern uint32_t p4_user_machine_sp;

extern const uint8_t p4_user_ecall_timer[];
extern const uint8_t p4_user_irq_wait_start[];
extern const uint8_t p4_user_irq_wait_end[];

bool p4_user_handle_irq(p4_trap_frame_t *frame);

int p4_user_enter(
    uintptr_t entry,
    uintptr_t stack_top
);

void p4_user_machine_resume(void);

bool p4_user_handle_ecall(
    p4_trap_frame_t *frame
);

bool p4_user_handle_fault(
    p4_trap_frame_t *frame
);

bool p4_user_test(
    uintptr_t code_base,
    uintptr_t data_base,
    size_t region_size
);

#endif
#endif

