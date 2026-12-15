/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include "riscv/rvruntime-frames.h"
#include "soc/assist_debug_reg.h"
#include "../observer_protocol.h"

#define P4_LP_POLL_LIMIT UINT32_C(2000000)

volatile uint32_t phase;
volatile uint32_t request;
volatile uint32_t park_start;
volatile uint32_t park_end;
volatile uint32_t recorder_hash;
volatile uint32_t sample_pc;
volatile uint32_t sample_sp;
volatile uint32_t sample_exception_pc;
volatile uint32_t sample_check;
volatile uint32_t fault_cause;
volatile uint32_t fault_value;

void ulp_lp_core_panic_handler(RvExcFrame *frame, int cause)
{
    fault_cause = (uint32_t)cause;
    fault_value = (uint32_t)frame->mtval;
    p4_lp_fence();
    phase = P4_LP_FAULT;
    p4_lp_fence();
    /* Preserve the fault record until CPU0 reports it or the RWDT expires. */
    for (;;)
        __asm__ volatile("wfi");
}

int main(void)
{
    uint32_t token = 0;

    phase = P4_LP_READY;
    p4_lp_fence();
    for (uint32_t attempt = 0; attempt < P4_LP_POLL_LIMIT; ++attempt) {
        token = request;
        if (token != 0)
            break;
    }
    if (token != 0) {
        p4_lp_fence();
        phase = P4_LP_READING;
        p4_lp_fence();
        for (uint32_t attempt = 0; attempt < P4_LP_POLL_LIMIT; ++attempt) {
            uint32_t pc = REG_READ(ASSIST_DEBUG_CORE_0_RCD_PDEBUGPC_REG);

            sample_pc = pc;
            if (pc < park_start || pc >= park_end)
                continue;

            sample_sp = REG_READ(ASSIST_DEBUG_CORE_0_RCD_PDEBUGSP_REG);
            sample_exception_pc = REG_READ(ASSIST_DEBUG_CORE_0_LASTPC_BEFORE_EXCEPTION_REG);
            sample_check = p4_lp_check(token, pc, sample_sp, sample_exception_pc,
                                       recorder_hash);
            p4_lp_fence();
            phase = P4_LP_COMMITTED;
            p4_lp_fence();
            return 0;
        }
    }
    p4_lp_fence();
    phase = P4_LP_TIMEOUT;
    p4_lp_fence();
    return 0;
}
