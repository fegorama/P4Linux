/* SPDX-License-Identifier: GPL-2.0-only */
#include "riscv/rvruntime-frames.h"
#include "soc/assist_debug_reg.h"
#include "soc/lp_clkrst_reg.h"
#include "soc/reset_reasons.h"
#include "soc/trace_reg.h"
#include "ulp_lp_core_utils.h"
#include "p4linux/p4fr_core.h"
#include "p4linux/p4_ipc_cpu_trace_abi.h"
#include "../ipc_lp_observer.h"

volatile struct p4_ipc_lp_state ipc_lp_state;

static uint32_t hp_reset_cause(void)
{
    return REG_GET_FIELD(LP_CLKRST_RESET_CAUSE_REG, LP_CLKRST_HPCORE0_RESET_CAUSE);
}

#define TRACE_CURSOR_POLL_US 20U
/* Events emitted by the unchanged native IPC recorder profile. */
#define PIPE_READ_ENTER 0x0702U
#define BFLT_USER_RETURN 0x070fU
#define BFLT_PRODUCER 0x0716U
#define BFLT_CONSUMER 0x0717U

static void observe_cursor(uint32_t cursor, uint32_t *previous, uint32_t *wraps)
{
    if (cursor >= P4_IPC_CPU_TRACE_DATA && cursor < P4_IPC_CPU_TRACE_END &&
        !(cursor & 3U)) {
        if (cursor < *previous)
            ++*wraps;
        *previous = cursor;
    }
}

static void drain_trace(uint32_t sequence, uint32_t pc, uint32_t previous, uint32_t wraps)
{
    const volatile uint32_t *buffer = (const volatile void *)P4_IPC_CPU_TRACE_DATA;
    uint32_t hash = UINT32_C(2166136261);
    uint32_t fifo;

    REG_WRITE(TRACE_TRIGGER_REG(0), TRACE_TRIGGER_OFF | TRACE_MEM_LOOP);
    p4_ipc_lp_fence();
    for (unsigned int attempt = 0; attempt < 20000; ++attempt) {
        fifo = REG_READ(TRACE_FIFO_STATUS_REG(0));
        if ((fifo & (TRACE_FIFO_EMPTY | TRACE_WORK_STATUS_M)) == TRACE_FIFO_EMPTY)
            break;
    }

    const uint32_t cursor = REG_READ(TRACE_MEM_CURRENT_ADDR_REG(0));
    const uint32_t interrupts = REG_READ(TRACE_INTR_RAW_REG(0));
    ipc_lp_state.trace_pc = pc;
    ipc_lp_state.trace_cursor = cursor;
    ipc_lp_state.trace_fifo = fifo;
    ipc_lp_state.trace_interrupts = interrupts;
    observe_cursor(cursor, &previous, &wraps);
    ipc_lp_state.trace_wraps = wraps;
    if (cursor >= P4_IPC_CPU_TRACE_DATA && cursor < P4_IPC_CPU_TRACE_END &&
        !(cursor & 3U) && !(interrupts & TRACE_FIFO_OVERFLOW_INTR_RAW) &&
        (fifo & 7U) == TRACE_FIFO_EMPTY) {
        for (uint32_t index = 0; index < P4_IPC_CPU_TRACE_ACTIVE_CAPACITY / sizeof(*buffer); ++index)
            hash = (hash ^ buffer[index]) * UINT32_C(16777619);
        ipc_lp_state.trace_hash = hash;
    }
    if (hp_reset_cause() == RESET_REASON_CHIP_POWER_ON) {
        p4_ipc_lp_fence();
        ipc_lp_state.trace_sequence = sequence;
        p4_ipc_lp_fence();
    }
}

void ulp_lp_core_panic_handler(RvExcFrame *frame, int cause)
{
    ipc_lp_state.fault_value = frame->mtval;
    p4_ipc_lp_fence();
    ipc_lp_state.fault_cause = (uint32_t)cause;
    p4_ipc_lp_fence();
    ulp_lp_core_halt();
}

int main(void)
{
    const volatile struct p4fr_buffer *recorder = (const volatile void *)P4FR_BASE;
    uint32_t generation;
    struct p4fr_event event;
    uint32_t cause;
    uint32_t next_slot = 1;
    uint32_t producer = 0;
    uint32_t consumer = 0;
    uint32_t previous_cursor = P4_IPC_CPU_TRACE_DATA;
    uint32_t trace_wraps = 0;
    uint32_t stable_count = 0;

    ipc_lp_state.ready = P4_IPC_LP_READY;
    p4_ipc_lp_fence();
    /* A fresh sequence-one ARM is the only trigger for this boot. */
    for (;;) {
        generation = recorder->header.generation;
        if (generation != ipc_lp_state.previous_generation &&
            p4fr_read(recorder, 0, &event) == P4FR_OK &&
            event.sequence == 1 && event.event_id == P4_IPC_LP_ARM_EVENT &&
            generation == recorder->header.generation)
            break;
        ulp_lp_core_delay_us(100);
    }

    const uint32_t arm_commit = event.commit;
    ipc_lp_state.arm_commit = arm_commit;
    p4_ipc_lp_fence();
    ipc_lp_state.generation = generation;
    for (uint32_t sequence = 1; sequence <= P4_IPC_LP_ATTEMPTS; sequence++) {
        volatile struct p4_ipc_lp_sample *slot =
            &ipc_lp_state.samples[(sequence - 1U) % P4_IPC_LP_SLOTS];
        struct p4_ipc_lp_sample sample = { .sequence = sequence };

        cause = hp_reset_cause();
        if (cause != RESET_REASON_CHIP_POWER_ON)
            break;
        p4_ipc_lp_fence();
        __asm__ volatile("csrr %0, mcycle" : "=r"(sample.cycle));
        sample.pc = REG_READ(ASSIST_DEBUG_CORE_0_RCD_PDEBUGPC_REG);
        sample.sp = REG_READ(ASSIST_DEBUG_CORE_0_RCD_PDEBUGSP_REG);
        sample.exception_pc = REG_READ(ASSIST_DEBUG_CORE_0_LASTPC_BEFORE_EXCEPTION_REG);
        sample.pc_after = REG_READ(ASSIST_DEBUG_CORE_0_RCD_PDEBUGPC_REG);
        p4_ipc_lp_fence();
        cause = hp_reset_cause();
        if (cause != RESET_REASON_CHIP_POWER_ON)
            break;

        slot->commit = 0;
        p4_ipc_lp_fence();
        slot->sequence = sample.sequence;
        slot->cycle = sample.cycle;
        slot->pc = sample.pc;
        slot->sp = sample.sp;
        slot->exception_pc = sample.exception_pc;
        slot->pc_after = sample.pc_after;
        p4_ipc_lp_fence();
        slot->commit = p4_ipc_lp_commit(generation, arm_commit, &sample);
        p4_ipc_lp_fence();
        /* Keep the context ring running after the workload-triggered TRACE stop. */
        for (unsigned int elapsed = 0; elapsed < P4_IPC_LP_PERIOD_US;
             elapsed += TRACE_CURSOR_POLL_US) {
            if (!ipc_lp_state.trace_stop_reason) {
                if (ipc_lp_state.trace_start_event)
                    observe_cursor(REG_READ(TRACE_MEM_CURRENT_ADDR_REG(0)),
                                   &previous_cursor, &trace_wraps);
                while (next_slot < P4FR_CAPACITY &&
                       p4fr_read(recorder, next_slot, &event) == P4FR_OK &&
                       event.sequence == next_slot + 1U &&
                       recorder->header.generation == generation) {
                    ++next_slot;
                    if (event.event_id == BFLT_PRODUCER)
                        producer = event.arg0;
                    else if (event.event_id == BFLT_CONSUMER)
                        consumer = event.arg0;
                    else if (event.event_id == BFLT_USER_RETURN && producer &&
                        event.arg0 == producer && !ipc_lp_state.trace_start_event &&
                        hp_reset_cause() == RESET_REASON_CHIP_POWER_ON) {
                        /* The role slot is at the start of the recorder's reserved header. */
                        ipc_lp_state.producer_expected = recorder->header.reserved[2];
                        ipc_lp_state.producer_pid = recorder->header.reserved[8];
                        ipc_lp_state.producer_entered_before = recorder->header.reserved[3];
                        ipc_lp_state.producer_returned_before = recorder->header.reserved[4];
                        p4_ipc_lp_fence();
                        ipc_lp_state.trace_start_event = event.sequence;
                        ipc_lp_state.trace_start_commit = event.commit;
                        REG_WRITE(TRACE_TRIGGER_REG(0), TRACE_TRIGGER_ON | TRACE_MEM_LOOP);
                        p4_ipc_lp_fence();
                        ipc_lp_state.producer_entered_after = recorder->header.reserved[3];
                        ipc_lp_state.producer_returned_after = recorder->header.reserved[4];
                        ipc_lp_state.trace_start_cursor = REG_READ(TRACE_MEM_CURRENT_ADDR_REG(0));
                    } else if (event.event_id == PIPE_READ_ENTER &&
                             ipc_lp_state.trace_start_event && consumer &&
                             event.arg0 == consumer && event.arg1 != 0 &&
                             hp_reset_cause() == RESET_REASON_CHIP_POWER_ON) {
                        ipc_lp_state.trace_stop_event = event.sequence;
                        ipc_lp_state.trace_stop_commit = event.commit;
                        ipc_lp_state.trace_stop_reason = P4_IPC_LP_STOP_EVENT;
                        drain_trace(sequence, REG_READ(ASSIST_DEBUG_CORE_0_RCD_PDEBUGPC_REG),
                                    previous_cursor, trace_wraps);
                        break;
                    }
                }
            }
            ulp_lp_core_delay_us(TRACE_CURSOR_POLL_US);
        }
        const uint32_t expected = ipc_lp_state.producer_expected;
        if (ipc_lp_state.trace_start_event && !ipc_lp_state.trace_stop_reason &&
            expected && sample.pc == expected && sample.pc_after == expected)
            ++stable_count;
        else
            stable_count = 0;
        if (stable_count >= P4_IPC_LP_STABLE_SAMPLES &&
            hp_reset_cause() == RESET_REASON_CHIP_POWER_ON) {
            const uint32_t pc = REG_READ(ASSIST_DEBUG_CORE_0_RCD_PDEBUGPC_REG);

            if (pc == expected && hp_reset_cause() == RESET_REASON_CHIP_POWER_ON) {
                ipc_lp_state.trace_stable_count = stable_count;
                ipc_lp_state.trace_stop_reason = P4_IPC_LP_STOP_STABLE;
                drain_trace(sequence, pc, previous_cursor, trace_wraps);
            } else {
                stable_count = 0;
            }
        }
        if (sequence >= P4_IPC_LP_DEADLINE_SEQUENCE &&
            ipc_lp_state.trace_start_event && !ipc_lp_state.trace_stop_reason &&
            hp_reset_cause() == RESET_REASON_CHIP_POWER_ON) {
            ipc_lp_state.trace_stop_reason = P4_IPC_LP_STOP_DEADLINE;
            drain_trace(sequence, REG_READ(ASSIST_DEBUG_CORE_0_RCD_PDEBUGPC_REG),
                        previous_cursor, trace_wraps);
        }
    }
    ipc_lp_state.reset_cause = cause;
    p4_ipc_lp_fence();
    return 0;
}
