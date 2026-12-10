/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Protected CSR probe instructions.
 */

    .section .iram1.p4_csr_probe, "ax", @progbits
    .option push
    .option norvc

    .macro P4_CSR_READER name, csr

    .balign 4
    .global p4_probe_\name
    .type p4_probe_\name, @function

p4_probe_\name:

    .global p4_probe_\name\()_pc

p4_probe_\name\()_pc:

    csrr t0, \csr

    sw t0, 0(a0)
    li a0, 0
    ret

    .global p4_probe_\name\()_resume

p4_probe_\name\()_resume:

    li a0, -1
    ret

    .size p4_probe_\name, .-p4_probe_\name

    .endm

    P4_CSR_READER misa,          0x301
    P4_CSR_READER mcounteren,    0x306
    P4_CSR_READER mcountinhibit, 0x320
    P4_CSR_READER mcycle,        0xb00
    P4_CSR_READER mcycleh,       0xb80
    P4_CSR_READER cycle,         0xc00
    P4_CSR_READER cycleh,        0xc80

    .balign 4
    .global p4_probe_illegal
    .type p4_probe_illegal, @function

p4_probe_illegal:

    .global p4_probe_illegal_pc

p4_probe_illegal_pc:

    .word 0x00000000

    li a0, 0
    ret

    .global p4_probe_illegal_resume

p4_probe_illegal_resume:

    li a0, -1
    ret

    .size p4_probe_illegal, .-p4_probe_illegal

    .option pop
