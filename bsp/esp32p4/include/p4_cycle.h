/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * P4Linux native RISC-V cycle counter.
 */

#ifndef P4_CYCLE_H
#define P4_CYCLE_H

#include <stdint.h>

#define P4_CYCLE_OK          0
#define P4_CYCLE_ERR_ARG    -1
#define P4_CYCLE_ERR_RETRY  -2

#define P4_CYCLE_MAX_RETRIES 8U

int p4_cycle_read64(uint64_t *value);
void p4_cycle_test(void);

#endif
