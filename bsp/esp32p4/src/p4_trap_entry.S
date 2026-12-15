
#include "p4_trap.h"

    .section .iram1.p4_trap, "ax", @progbits
    .option push
    .option norvc

    .balign 64
    .global p4_trap_entry
    .type p4_trap_entry, @function

p4_trap_entry:

    /*
     * Stack exchange:
     *
     * M-mode: mscratch = 0
     * U-mode: mscratch = kernel stack
     */

    csrrw sp, mscratch, sp

    bnez sp, .Ltrap_from_user

    /*
     * Trap from M-mode.
     * Recover the original machine stack.
     */

    csrrw sp, mscratch, sp

    addi sp, sp, -P4_TRAP_FRAME_SIZE

    sw t0, 20(sp)

    addi t0, sp, P4_TRAP_FRAME_SIZE
    sw t0, 8(sp)

    j .Ltrap_save_context

.Ltrap_from_user:

    /*
     * Trap from U-mode.
     *
     * sp       = trusted machine stack
     * mscratch = original user stack
     */

    addi sp, sp, -P4_TRAP_FRAME_SIZE

    sw t0, 20(sp)

    csrr t0, mscratch
    sw t0, 8(sp)

    /*
     * Any subsequent trap must be treated
     * as originating from machine mode.
     */

#ifdef P4_CPU_TRACE_FILTER_TEST
    .global p4_trap_trace_match_end
p4_trap_trace_match_end:
#endif
    csrw mscratch, zero

.Ltrap_save_context:

    /* Save integer registers */

    sw zero,   0(sp)
    sw ra,     4(sp)
    sw gp,    12(sp)
    sw tp,    16(sp)

    /* t0 and original sp already saved */

    sw t1,    24(sp)
    sw t2,    28(sp)
    sw s0,    32(sp)
    sw s1,    36(sp)
    sw a0,    40(sp)
    sw a1,    44(sp)
    sw a2,    48(sp)
    sw a3,    52(sp)
    sw a4,    56(sp)
    sw a5,    60(sp)
    sw a6,    64(sp)
    sw a7,    68(sp)
    sw s2,    72(sp)
    sw s3,    76(sp)
    sw s4,    80(sp)
    sw s5,    84(sp)
    sw s6,    88(sp)
    sw s7,    92(sp)
    sw s8,    96(sp)
    sw s9,   100(sp)
    sw s10,  104(sp)
    sw s11,  108(sp)
    sw t3,   112(sp)
    sw t4,   116(sp)
    sw t5,   120(sp)
    sw t6,   124(sp)

    /* Save machine CSRs */

    csrr t0, mepc
    sw t0, 128(sp)

    csrr t0, mstatus
    sw t0, 132(sp)

    csrr t0, mcause
    sw t0, 136(sp)

    csrr t0, mtval
    sw t0, 140(sp)

    /*
     * Restore the trusted machine global pointer.
     * Disable relaxation to prevent gp-relative
     * address generation.
     */

    .option push
    .option norelax
    la gp, __global_pointer$



    .option pop

    /*
     * Recover the trusted machine thread pointer
     * when the interrupted context was U-mode.
     */

    lw t0, 132(sp)
    li t1, 0x1800
    and t0, t0, t1

    bnez t0, .Ltrap_call_handler

    .option push
    .option norelax
    la t0, p4_trap_kernel_tp
    .option pop

    lw tp, 0(t0)

.Ltrap_call_handler:

    mv a0, sp
    call p4_trap_handler

    /*
     * Prepare mscratch according to the
     * destination privilege level.
     */

    lw t0, 132(sp)
    li t1, 0x1800
    and t0, t0, t1

    bnez t0, .Ltrap_return_machine

    /*
     * Returning to U-mode:
     * preserve the trusted machine stack.
     */

    addi t0, sp, P4_TRAP_FRAME_SIZE
    csrw mscratch, t0

    j .Ltrap_restore_csrs

.Ltrap_return_machine:

    csrw mscratch, zero

.Ltrap_restore_csrs:

    /* Restore CLIC context */

    lw t0, 136(sp)
    csrw mcause, t0

    lw t0, 132(sp)
    csrw mstatus, t0

    lw t0, 128(sp)
    csrw mepc, t0

    /* Restore integer registers */

    lw ra,     4(sp)
    lw gp,    12(sp)
    lw tp,    16(sp)
    lw t0,    20(sp)
    lw t1,    24(sp)
    lw t2,    28(sp)
    lw s0,    32(sp)
    lw s1,    36(sp)
    lw a0,    40(sp)
    lw a1,    44(sp)
    lw a2,    48(sp)
    lw a3,    52(sp)
    lw a4,    56(sp)
    lw a5,    60(sp)
    lw a6,    64(sp)
    lw a7,    68(sp)
    lw s2,    72(sp)
    lw s3,    76(sp)
    lw s4,    80(sp)
    lw s5,    84(sp)
    lw s6,    88(sp)
    lw s7,    92(sp)
    lw s8,    96(sp)
    lw s9,   100(sp)
    lw s10,  104(sp)
    lw s11,  108(sp)
    lw t3,   112(sp)
    lw t4,   116(sp)
    lw t5,   120(sp)
    lw t6,   124(sp)

    /* Restore destination stack */

    lw sp, 8(sp)

    mret

    .size p4_trap_entry, .-p4_trap_entry


    /*
     * Controlled ECALL test.
     * Verify caller-saved register preservation.
     */

    .balign 4
    .global p4_test_ecall
    .type p4_test_ecall, @function

p4_test_ecall:

    li t0, 0x11223344
    li t1, 0x55667788
    li t2, 0x12345678
    li a0, 0x13572468
    li a7, 0x5034

    .global p4_test_ecall_pc

p4_test_ecall_pc:
    ecall

    .global p4_test_ecall_resume

p4_test_ecall_resume:

    li t3, 0x11223344
    bne t0, t3, .Ltest_fail

    li t3, 0x55667788
    bne t1, t3, .Ltest_fail

    li t3, 0x12345678
    bne t2, t3, .Ltest_fail

    li t3, 0x13572468
    bne a0, t3, .Ltest_fail

    li t3, 0x5034
    bne a7, t3, .Ltest_fail

    li a0, 0
    ret

.Ltest_fail:
    li a0, -1
    ret

    .size p4_test_ecall, .-p4_test_ecall


    /*
     * Controlled illegal instruction test.
     */

    .balign 4
    .global p4_test_illegal
    .type p4_test_illegal, @function

p4_test_illegal:

    .global p4_test_illegal_pc

p4_test_illegal_pc:
    .word 0x00000000

    .global p4_test_illegal_resume

p4_test_illegal_resume:
    ret

    .size p4_test_illegal, .-p4_test_illegal

    /*
     * ATOMIC14: reservation across a synchronous trap.
     *
     * a0: target address
     * a1: new value
     * a2: pointer to previous value
     *
     * Returns SC status in a0.
     */

    .balign 4
    .global p4_atomic_ecall_lrsc
    .type p4_atomic_ecall_lrsc, @function

p4_atomic_ecall_lrsc:

    li a7, 0x5035

    lr.w.aq t0, (a0)

    .global p4_atomic_ecall_pc

p4_atomic_ecall_pc:
    ecall

    .global p4_atomic_ecall_resume

p4_atomic_ecall_resume:

    sc.w.rl t1, a1, (a0)

    sw t0, 0(a2)

    mv a0, t1

    ret

    .size p4_atomic_ecall_lrsc, .-p4_atomic_ecall_lrsc

    .option pop

