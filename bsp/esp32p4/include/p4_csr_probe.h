/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * P4Linux protected RISC-V CSR access.
 */

#ifndef P4_CSR_PROBE_H
#define P4_CSR_PROBE_H

#include <stdint.h>
#include "p4_trap.h"

#define P4_CSR_MISA           0x301
#define P4_CSR_MCOUNTEREN     0x306
#define P4_CSR_MCOUNTINHIBIT  0x320
#define P4_CSR_MCYCLE         0xB00
#define P4_CSR_MCYCLEH        0xB80
#define P4_CSR_CYCLE          0xC00
#define P4_CSR_CYCLEH         0xC80

#define P4_CSR_OK              0
#define P4_CSR_UNSUPPORTED    -1
#define P4_CSR_INVALID        -2

int p4_csr_probe_read(uint32_t csr, uint32_t *value);

int p4_csr_probe_handle_trap(p4_trap_frame_t *frame);

void p4_csr_probe_test(void);
void p4_csr_probe_run(void);

#endif
