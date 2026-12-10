/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef P4_IPC_RETAINED_TRACE_H
#define P4_IPC_RETAINED_TRACE_H

#include <stdbool.h>
#include <stdint.h>

bool p4_ipc_export_retained(uint32_t saved_pc);

#endif
