.section .iram1.p4_handoff, "ax", @progbits

.option push
.option norvc

.balign 16

.global p4_handoff_enter
.type p4_handoff_enter, @function

/*
 * RV32 ABI:
 *
 * a0 = hartid
 * a1 = physical DTB address
 * a2 = kernel entry address
 */

p4_handoff_enter:

    csrci   mstatus, 8

    li      t0, 0x00020000
    csrc    mstatus, t0

    csrw    mscratch, zero

    mv      t0, a2

    fence   rw, rw
    fence.i

    jr      t0

.size p4_handoff_enter, . - p4_handoff_enter

.option pop

