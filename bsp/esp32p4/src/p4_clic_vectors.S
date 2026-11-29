    .section .iram1.p4_clic_vectors, "ax", @progbits

    .balign 64

    .global p4_clic_vectors
    .type p4_clic_vectors, @object

p4_clic_vectors:

    .rept 48
        .word p4_trap_entry
    .endr

    .size p4_clic_vectors, .-p4_clic_vectors

