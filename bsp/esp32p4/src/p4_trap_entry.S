
#include "p4_trap.h"

    .section .iram1.p4_trap, "ax", @progbits
    .option push
    .option norvc

    .balign 64
    .global p4_trap_entry
    .type p4_trap_entry, @function

p4_trap_entry:

    /* Allocate trap frame */
    addi sp, sp, -P4_TRAP_FRAME_SIZE

    /* Save integer registers */
    sw zero,   0(sp)
    sw ra,     4(sp)
    sw gp,    12(sp)
    sw tp,    16(sp)
    sw t0,    20(sp)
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

    /* Save original stack pointer */
    addi t0, sp, P4_TRAP_FRAME_SIZE
    sw t0, 8(sp)

    /* Save machine CSRs */
    csrr t0, mepc
    sw t0, 128(sp)

    csrr t0, mstatus
    sw t0, 132(sp)

    csrr t0, mcause
    sw t0, 136(sp)

    csrr t0, mtval
    sw t0, 140(sp)

    /* Call native C trap handler */
    mv a0, sp
    call p4_trap_handler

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

    /* Restore original stack pointer */
    lw sp, 8(sp)

    /* Return from exception */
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

    .option pop

