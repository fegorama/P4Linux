/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef P4_RWDT_APB_RECOVERY_H
#define P4_RWDT_APB_RECOVERY_H

#include <stdbool.h>

#include "esp_rom_sys.h"
#include "hal/timer_ll.h"
#include "p4_mmio.h"
#include "soc/hp_sys_clkrst_reg.h"
#include "soc/reset_reasons.h"

static inline bool p4_rwdt_apb_recover(void)
{
    if (esp_rom_get_reset_reason(0) != RESET_REASON_CORE_RWDT ||
        (p4_mmio_read32(HP_SYS_CLKRST_SOC_CLK_CTRL2_REG) &
         HP_SYS_CLKRST_REG_TIMERGRP0_APB_CLK_EN_M))
        return false;

    /* The HP reset can retain the gate closed by the preceding boot. */
    _timer_ll_enable_bus_clock(0, true);
    p4_mmio_fence();
    return true;
}

static inline void p4_rwdt_apb_restore(bool restore_gate)
{
    if (restore_gate) {
        _timer_ll_enable_bus_clock(0, false);
        p4_mmio_fence();
    }
}

#endif
