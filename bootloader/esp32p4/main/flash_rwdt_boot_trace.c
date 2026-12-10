/* SPDX-License-Identifier: GPL-2.0-only */

#include <stdbool.h>
#include <stdint.h>

#include "esp_rom_sys.h"
#include "p4_mmio.h"
#include "soc/lp_clkrst_reg.h"
#include "soc/lp_wdt_reg.h"
#include "soc/rtc.h"

#ifdef P4_FLASH_RWDT_APB_RECOVERY
#include "hal/timer_ll.h"
#include "soc/hp_sys_clkrst_reg.h"
#include "soc/reset_reasons.h"
#endif

bool __real_esp_psram_extram_test(void);
void __real_esp_clk_init(void);
void __real_rtc_clk_slow_src_set(soc_rtc_slow_clk_src_t source);
uint32_t __real_rtc_clk_cal(rtc_cal_sel_t clock, uint32_t cycles);
void __real_esp_perip_clk_init(void);

enum { MAX_CAL_TRACES = 4 };

static bool tracing_clock_init;
static bool traced_slow_source;
static unsigned int cal_attempts;

static void trace_boot_rwdt(const char *point)
{
    uint32_t cycle;
    uint32_t config;
    uint32_t hold;
    uint32_t slow;

    /* Raw CPU cycles mark event order. CPU frequency can change at clock init. */
    __asm__ volatile ("csrr %0, mcycle" : "=r"(cycle) :: "memory");
    config = p4_mmio_read32(LP_WDT_CONFIG0_REG);
    hold = p4_mmio_read32(LP_WDT_CONFIG1_REG);
    slow = p4_mmio_read32(LP_CLKRST_LP_CLK_CONF_REG) & LP_CLKRST_SLOW_CLK_SEL_M;

    esp_rom_printf("[RWDT-BOOT] %s c=%08x cfg=%08x hold=%u slow=%u\n",
                   point, (unsigned int)cycle, (unsigned int)config,
                   (unsigned int)hold,
                   (unsigned int)(slow >> LP_CLKRST_SLOW_CLK_SEL_S));
}

bool __wrap_esp_psram_extram_test(void)
{
    bool passed;

    trace_boot_rwdt("psram-in");
    passed = __real_esp_psram_extram_test();
    trace_boot_rwdt("psram-out");
    return passed;
}

void __wrap_esp_clk_init(void)
{
#ifdef P4_FLASH_RWDT_APB_RECOVERY
    uint32_t bus = p4_mmio_read32(HP_SYS_CLKRST_SOC_CLK_CTRL2_REG);
    bool restore_gate =
        !(bus & HP_SYS_CLKRST_REG_TIMERGRP0_APB_CLK_EN_M) &&
        esp_rom_get_reset_reason(0) == RESET_REASON_CORE_RWDT;
#endif

    trace_boot_rwdt("clk-in");
#ifdef P4_FLASH_RWDT_APB_RECOVERY
    /*
     * The HP reset can retain the APB gate set by the previous boot.
     * CPU0 owns clock setup here. Restore the gate after calibration.
     */
    if (restore_gate) {
        _timer_ll_enable_bus_clock(0, true);
        p4_mmio_fence();
    }
#endif
    traced_slow_source = false;
    cal_attempts = 0;
    tracing_clock_init = true;
    __real_esp_clk_init();
    tracing_clock_init = false;
#ifdef P4_FLASH_RWDT_APB_RECOVERY
    if (restore_gate) {
        _timer_ll_enable_bus_clock(0, false);
        p4_mmio_fence();
    }
#endif
    trace_boot_rwdt("clk-out");
}

void __wrap_rtc_clk_slow_src_set(soc_rtc_slow_clk_src_t source)
{
    bool trace = tracing_clock_init && !traced_slow_source;

    if (trace) {
        traced_slow_source = true;
        /* SDK stage-0 configuration precedes slow-clock selection. */
        trace_boot_rwdt("slow-src-in");
    }
    __real_rtc_clk_slow_src_set(source);
    if (trace)
        trace_boot_rwdt("slow-src-out");
}

uint32_t __wrap_rtc_clk_cal(rtc_cal_sel_t clock, uint32_t cycles)
{
    unsigned int attempt;
    uint32_t result;

    if (!tracing_clock_init || cal_attempts == MAX_CAL_TRACES)
        return __real_rtc_clk_cal(clock, cycles);

    attempt = ++cal_attempts;
    esp_rom_printf("[RWDT-BOOT] cal-in attempt=%u clock=%u cycles=%u\n",
                   attempt, (unsigned int)clock, (unsigned int)cycles);
    result = __real_rtc_clk_cal(clock, cycles);
    esp_rom_printf("[RWDT-BOOT] cal-out attempt=%u result=%u\n",
                   attempt, (unsigned int)result);
    return result;
}

void __wrap_esp_perip_clk_init(void)
{
    trace_boot_rwdt("perip-in");
    __real_esp_perip_clk_init();
    trace_boot_rwdt("perip-out");
}

void p4_flash_rwdt_trace_bsp_entry(void)
{
    trace_boot_rwdt("bsp-in");
}
