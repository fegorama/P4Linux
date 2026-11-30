
#ifndef P4_TRAP_H
#define P4_TRAP_H

#define P4_TRAP_FRAME_SIZE       144
#define P4_MCAUSE_INTERRUPT      0x80000000
#define P4_MCAUSE_REASON_MASK    0x00000FFF

#define P4_EXC_ILLEGAL_INSN      2
#define P4_EXC_LOAD_ACCESS       5
#define P4_EXC_STORE_ACCESS      7
#define P4_EXC_ECALL_U           8
#define P4_EXC_ECALL_M           11
#define P4_EXC_INSN_ACCESS       1
#define P4_EXC_ILLEGAL_INSN      2
#define P4_EXC_LOAD_ACCESS       5
#define P4_EXC_STORE_ACCESS      7
#define P4_EXC_ECALL_U           8
#define P4_EXC_ECALL_M           11

#define P4_MTVEC_CLIC_MODE       3

#ifndef __ASSEMBLER__

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t x[32];
    uint32_t mepc;
    uint32_t mstatus;
    uint32_t mcause;
    uint32_t mtval;
} p4_trap_frame_t;

_Static_assert(sizeof(p4_trap_frame_t) == 144,
               "Invalid trap frame size");

_Static_assert(offsetof(p4_trap_frame_t, mepc) == 128,
               "Invalid MEPC offset");

_Static_assert(offsetof(p4_trap_frame_t, mstatus) == 132,
               "Invalid MSTATUS offset");

_Static_assert(offsetof(p4_trap_frame_t, mcause) == 136,
               "Invalid MCAUSE offset");

_Static_assert(offsetof(p4_trap_frame_t, mtval) == 140,
               "Invalid MTVAL offset");

void p4_trap_init(void);
void p4_trap_entry(void);
void p4_trap_handler(p4_trap_frame_t *frame);
void p4_trap_test(void);

#endif
#endif

