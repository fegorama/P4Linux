/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef P4_IPC_CPU_TRACE_ABI_H
#define P4_IPC_CPU_TRACE_ABI_H

#ifdef __KERNEL__
#include <linux/types.h>
typedef u32 p4_ipc_trace_u32;
#else
#include <stdint.h>
typedef uint32_t p4_ipc_trace_u32;
#endif

#define P4_IPC_CPU_TRACE_BASE        0x4ff16c80U
#define P4_IPC_CPU_TRACE_HEADER_SIZE 64U
#define P4_IPC_CPU_TRACE_CAPACITY    4096U
#define P4_IPC_CPU_TRACE_ACTIVE_CAPACITY 16384U
#define P4_IPC_CPU_TRACE_SIZE        (P4_IPC_CPU_TRACE_HEADER_SIZE + P4_IPC_CPU_TRACE_CAPACITY)
#define P4_IPC_CPU_TRACE_DATA        (P4_IPC_CPU_TRACE_BASE + P4_IPC_CPU_TRACE_HEADER_SIZE)
#define P4_IPC_CPU_TRACE_END         (P4_IPC_CPU_TRACE_DATA + P4_IPC_CPU_TRACE_ACTIVE_CAPACITY)
#define P4_IPC_CPU_TRACE_MAGIC       0x43523450U /* P4RC */
#define P4_IPC_CPU_TRACE_ACTIVE      0x41523450U /* P4RA */
#define P4_IPC_CPU_TRACE_FILL        0xa5U

struct p4_ipc_cpu_trace_header {
    p4_ipc_trace_u32 magic, pid, primary, ecall, secondary, phys, cursor, fifo;
    p4_ipc_trace_u32 interrupts, capacity, syscall, reserved[5];
};

#endif
