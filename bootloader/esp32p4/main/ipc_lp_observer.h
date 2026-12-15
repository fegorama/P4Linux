/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef P4_IPC_LP_OBSERVER_H
#define P4_IPC_LP_OBSERVER_H

#include <stdbool.h>
#include <stdint.h>

#define P4_IPC_LP_ARM_EVENT 0x0700U
#define P4_IPC_LP_READY 0x50344c50U
#define P4_IPC_LP_SLOTS 44U
#define P4_IPC_LP_ATTEMPTS 4096U
#define P4_IPC_LP_PERIOD_US 10000U
#define P4_IPC_LP_DEADLINE_SEQUENCE 1200U
#define P4_IPC_LP_STABLE_SAMPLES 10U
#define P4_IPC_LP_STOP_EVENT 1U
#define P4_IPC_LP_STOP_DEADLINE 2U
#define P4_IPC_LP_STOP_STABLE 3U

struct p4_ipc_lp_sample {
    uint32_t sequence;
    uint32_t cycle;
    uint32_t pc;
    uint32_t sp;
    uint32_t exception_pc;
    uint32_t pc_after;
    uint32_t commit;
};

struct p4_ipc_lp_state {
    uint32_t ready;
    uint32_t previous_generation;
    uint32_t generation;
    uint32_t arm_commit;
    uint32_t reset_cause;
    uint32_t fault_cause;
    uint32_t fault_value;
    struct p4_ipc_lp_sample samples[P4_IPC_LP_SLOTS];
    uint32_t trace_pc;
    uint32_t trace_cursor;
    uint32_t trace_fifo;
    uint32_t trace_interrupts;
    uint32_t trace_hash;
    uint32_t trace_sequence;
    uint32_t trace_wraps;
    uint32_t trace_stop_event;
    uint32_t trace_stop_commit;
    uint32_t trace_stop_reason;
    uint32_t trace_stable_count;
    uint32_t trace_start_event;
    uint32_t trace_start_commit;
    uint32_t trace_start_cursor;
    uint32_t producer_expected;
    uint32_t producer_pid;
    uint32_t producer_entered_before;
    uint32_t producer_returned_before;
    uint32_t producer_entered_after;
    uint32_t producer_returned_after;
};

static inline void p4_ipc_lp_fence(void)
{
    __asm__ volatile("fence iorw, iorw" ::: "memory");
}

static inline uint32_t p4_ipc_lp_commit(uint32_t generation, uint32_t arm_commit,
                                        const struct p4_ipc_lp_sample *sample)
{
    uint32_t check = P4_IPC_LP_READY ^ generation ^ arm_commit ^ sample->sequence ^
                     sample->cycle ^ sample->pc ^ sample->sp ^ sample->exception_pc ^
                     sample->pc_after;

    return check ? check : 1U;
}

bool p4_ipc_lp_start(void);
void p4_ipc_lp_export(void);

#endif
