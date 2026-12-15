/* SPDX-License-Identifier: Apache-2.0 */
#ifndef P4_CPU_TRACE_H
#define P4_CPU_TRACE_H

#include <stdbool.h>

#ifdef P4_CPU_TRACE_FILTER_TEST
#include <stdint.h>
bool p4_cpu_trace_begin(uintptr_t start_pc, uintptr_t end_pc);
#else
bool p4_cpu_trace_begin(void);
#endif
void p4_cpu_trace_stop_at_ecall(void);
bool p4_cpu_trace_export(void);

#ifdef P4_CPU_TRACE_RWDT_TEST
void p4_cpu_trace_read_after_reset(void);
void p4_cpu_trace_reset(void);
#endif

#ifdef P4_CPU_TRACE_ACTIVE_TEST
bool p4_cpu_trace_arm_active(void);
void p4_cpu_trace_park_active(void);
#endif

#endif
