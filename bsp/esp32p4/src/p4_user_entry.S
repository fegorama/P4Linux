#include "p4_user.h"

    .section .iram1.p4_user_entry,"ax",@progbits

    .option push
    .option norvc
    .option norelax

    .balign 4

    .global p4_user_enter
    .type p4_user_enter, @function

/*
 * a0 = user entry point
 * a1 = user stack top
 */

p4_user_enter:

    csrci mstatus, 8

    /* Preserve machine ABI context */

    addi sp, sp, -64

    sw ra,   0(sp)
    sw gp,   4(sp)
    sw tp,   8(sp)
    sw s0,  12(sp)
    sw s1,  16(sp)
    sw s2,  20(sp)
    sw s3,  24(sp)
    sw s4,  28(sp)
    sw s5,  32(sp)
    sw s6,  36(sp)
    sw s7,  40(sp)
    sw s8,  44(sp)
    sw s9,  48(sp)
    sw s10, 52(sp)
    sw s11, 56(sp)

    csrr t0, mstatus
    sw t0, 60(sp)

    /* Save trusted machine stack */

    la t0, p4_user_machine_sp
    sw sp, 0(t0)

    csrw mscratch, sp

    /* Set user entry point */

    csrw mepc, a0

    /*
     * CLIC: clear previous privilege and
     * previous interrupt-enable fields.
     */

    csrr t0, mcause
    li t1, 0x38000000
    not t1, t1
    and t0, t0, t1
    csrw mcause, t0

    /* Select U-mode */

    csrr t0, mstatus

    li t1, (P4_USER_MPP_MASK | P4_USER_MPIE | P4_USER_MIE | P4_USER_MPRV)

    not t1, t1
    and t0, t0, t1

    csrw mstatus, t0

    /* Switch to user stack */

    mv sp, a1

    /* Initialize user registers */

    li ra, 0
    li gp, 0
    li tp, 0

    li t0, 0
    li t1, 0
    li t2, 0

    li s0, 0
    li s1, 0

    li a0, 0
    li a1, 0
    li a2, 0
    li a3, 0
    li a4, 0
    li a5, 0
    li a6, 0
    li a7, 0

    li s2, 0
    li s3, 0
    li s4, 0
    li s5, 0
    li s6, 0
    li s7, 0
    li s8, 0
    li s9, 0
    li s10, 0
    li s11, 0

    li t3, 0
    li t4, 0
    li t5, 0
    li t6, 0

    mret

    .size p4_user_enter, .-p4_user_enter

    .global p4_user_machine_resume
    .type p4_user_machine_resume, @function

p4_user_machine_resume:

    /* Recover machine ABI context */

    lw ra,   0(sp)
    lw gp,   4(sp)
    lw tp,   8(sp)
    lw s0,  12(sp)
    lw s1,  16(sp)
    lw s2,  20(sp)
    lw s3,  24(sp)
    lw s4,  28(sp)
    lw s5,  32(sp)
    lw s6,  36(sp)
    lw s7,  40(sp)
    lw s8,  44(sp)
    lw s9,  48(sp)
    lw s10, 52(sp)
    lw s11, 56(sp)

    lw t0, 60(sp)

    addi sp, sp, 64

    csrw mscratch, zero

    csrw mstatus, t0

    ret

    .size p4_user_machine_resume, .-p4_user_machine_resume

/*
 * Relocatable user payload.
 * Native U-mode and PMP validation.
 */

    .balign 4

    .global p4_user_payload_start
    .global p4_user_payload_end

    .global p4_user_ecall_test
    .global p4_user_ecall_exit

    .global p4_user_load_fault
    .global p4_user_load_resume

    .global p4_user_store_fault
    .global p4_user_store_resume

    .global p4_user_exec_resume

    .global p4_user_ecall_timer
    .global p4_user_irq_wait_start
    .global p4_user_irq_wait_end

p4_user_payload_start:

    /*
     * USER-01 through USER-06:
     * arithmetic, stack and syscall.
     */

    li a0, 20
    li a1, 22

    add a0, a0, a1

    addi sp, sp, -16

    sw a0, 0(sp)

    li a0, 0

    lw a0, 0(sp)

    addi sp, sp, 16

#ifdef P4_CPU_TRACE_FILTER_TEST
    .global p4_user_trace_match_start
p4_user_trace_match_start:
#endif
    li a7, P4_USER_SYS_TEST

p4_user_ecall_test:

    ecall

    li t0, 43

    bne a0, t0, .Luser_failure

    /*
     * USER-08:
     * Read outside authorized PSRAM.
     */

    li t0, 0x48020000

p4_user_load_fault:

    lw t1, 0(t0)

    /*
     * Reaching this instruction means
     * that PMP did not deny the read.
     */

    j .Luser_failure

p4_user_load_resume:

    /*
     * USER-09:
     * Write into RX code region.
     *
     * Write the original first instruction
     * to avoid destructive code corruption
     * if PMP unexpectedly permits access.
     */

    li t0, 0x48010000
    li t1, 0x01400513

p4_user_store_fault:

    sw t1, 0(t0)

    j .Luser_failure

p4_user_store_resume:

    /*
     * USER-10:
     * Execute from RW data region.
     */

    li t0, 0x48000000

    jalr ra, 0(t0)

    /*
     * The data region contains RET.
     * Returning here means execution
     * was incorrectly permitted.
     */

    j .Luser_failure

p4_user_exec_resume:

    /*
     * USER-11:
     * Asynchronous timer interrupt.
     */

    li s0, 0x11223344
    li s1, 0x55667788
    li s2, 0x12345678
    li s3, 0x87654321

    li t1, 0x13572468
    li t2, 0x24681357

    li a2, 0xAABBCCDD
    li a3, 0x55AA55AA

    /* Interrupt notification register */

    li a6, 0

    /* Bounded wait */

    li t0, 100000000

    li a7, P4_USER_SYS_ARM_TIMER

p4_user_ecall_timer:

    ecall

p4_user_irq_wait_start:

    bnez a6, p4_user_irq_wait_end

    addi t0, t0, -1

    bnez t0, p4_user_irq_wait_start

    j .Luser_failure

p4_user_irq_wait_end:

    /*
     * USER-12:
     * Verify preserved integer registers.
     */

    li t3, 1
    bne a6, t3, .Luser_failure

    li t3, 0x11223344
    bne s0, t3, .Luser_failure

    li t3, 0x55667788
    bne s1, t3, .Luser_failure

    li t3, 0x12345678
    bne s2, t3, .Luser_failure

    li t3, 0x87654321
    bne s3, t3, .Luser_failure

    li t3, 0x13572468
    bne t1, t3, .Luser_failure

    li t3, 0x24681357
    bne t2, t3, .Luser_failure

    li t3, 0xAABBCCDD
    bne a2, t3, .Luser_failure

    li t3, 0x55AA55AA
    bne a3, t3, .Luser_failure

    li a0, 0

    j .Luser_exit

.Luser_failure:

    li a0, 1

.Luser_exit:

    li a7, P4_USER_SYS_EXIT

p4_user_ecall_exit:

    ecall

.Luser_halt:

    j .Luser_halt

p4_user_payload_end:

    .option pop

