/* SPDX-License-Identifier: GPL-2.0-only */
#include <inttypes.h>
#include <stdint.h>

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_rom_uart.h"
#include "esp32p4/rom/rtc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/cpu_utility_ll.h"
#include "hal/wdt_hal.h"
#include "p4linux/p4fr_abi.h"
#include "sdkconfig.h"
#include "soc/soc.h"
#include "ulp_lp_core.h"
#include "lp_observer.h"
#include "observer_protocol.h"

#define P4_LP_TEST_REQUEST UINT32_C(0x42525034)
#define P4_RWDT_TICKS UINT32_C(1500000)

extern uint32_t _rtc_ulp_memory_start;
extern const uint8_t lp_image_start[] asm("_binary_lp_observer_bin_start");
extern const uint8_t lp_image_end[] asm("_binary_lp_observer_bin_end");
extern const uint8_t p4_lp_park_start[], p4_lp_park_end[];

static uint32_t recorder_hash(void)
{
    const volatile uint32_t *words = (const volatile uint32_t *)(uintptr_t)P4FR_BASE;
    uint32_t hash = UINT32_C(2166136261);

    for (unsigned int index = 0; index < P4FR_SIZE / sizeof(*words); ++index)
        hash = (hash ^ words[index]) * UINT32_C(16777619);
    return hash;
}

static _Noreturn void finish(const char *result)
{
    esp_rom_printf("P4LP RESULT %s\n", result);
    for (;;)
        vTaskDelay(pdMS_TO_TICKS(1000));
}

static _Noreturn IRAM_ATTR __attribute__((noinline)) void park_cpu0(void)
{
    __asm__ volatile("csrci mstatus, 8\n"
                     "fence iorw, iorw\n"
                     "sw %1, 0(%0)\n"
                     "fence iorw, iorw\n"
                     ".global p4_lp_park_start\n"
                     "p4_lp_park_start:\n"
                     "j p4_lp_park_start\n"
                     ".global p4_lp_park_end\n"
                     "p4_lp_park_end:\n"
                     :: "r"(&ulp_request), "r"(P4_LP_TEST_REQUEST) : "memory");
    __builtin_unreachable();
}

void app_main(void)
{
    const uintptr_t lp_start = (uintptr_t)&_rtc_ulp_memory_start;
    const uintptr_t lp_limit = SOC_LP_RAM_HIGH - LP_ROM_DRAM_SIZE;
    const uint32_t hash = recorder_hash();
    const uint32_t phase = *(volatile uint32_t *)&ulp_phase;

    esp_rom_printf("P4LP MAP %08" PRIxPTR " %08" PRIxPTR " FR %08x %08x\n",
                   lp_start, lp_start + CONFIG_ULP_COPROC_RESERVE_MEM,
                   P4FR_BASE, P4FR_BASE + P4FR_SIZE);
    if (lp_start < P4FR_BASE + P4FR_SIZE || lp_start > lp_limit ||
        CONFIG_ULP_COPROC_RESERVE_MEM > lp_limit - lp_start)
        finish("FAIL_LAYOUT");

    if (esp_rom_get_reset_reason(0) == RESET_REASON_CORE_RWDT) {
        p4_lp_fence();
        esp_rom_printf("P4LP RECOVER phase=%08" PRIx32 " request=%08" PRIx32
                       " pc=%08" PRIx32 " sp=%08" PRIx32 " last_exception=%08" PRIx32
                       " check=%08" PRIx32 " fr_before=%08" PRIx32 " fr_after=%08" PRIx32 "\n",
                       phase, ulp_request, ulp_sample_pc, ulp_sample_sp, ulp_sample_exception_pc,
                       ulp_sample_check, ulp_recorder_hash, hash);
        esp_rom_printf("P4LP LPFAULT cause=%08" PRIx32 " value=%08" PRIx32 "\n",
                       ulp_fault_cause, ulp_fault_value);
        if (phase != P4_LP_COMMITTED || ulp_request != P4_LP_TEST_REQUEST ||
            ulp_sample_pc < (uintptr_t)p4_lp_park_start ||
            ulp_sample_pc >= (uintptr_t)p4_lp_park_end ||
            ulp_sample_check != p4_lp_check(ulp_request, ulp_sample_pc,
                                           ulp_sample_sp, ulp_sample_exception_pc,
                                           ulp_recorder_hash) ||
            ulp_recorder_hash != hash)
            finish("FAIL_RECOVERY");
        finish("PASS");
    }
    if (esp_rom_get_reset_reason(0) != RESET_REASON_CHIP_POWER_ON)
        finish("FAIL_RESET_REASON");

    ulp_lp_core_cfg_t config = {.wakeup_source = ULP_LP_CORE_WAKEUP_SOURCE_HP_CPU};
    const size_t lp_image_size = (uintptr_t)lp_image_end - (uintptr_t)lp_image_start;
    if (ulp_lp_core_load_binary(lp_image_start, lp_image_size) != ESP_OK)
        finish("FAIL_LOAD");
    if (recorder_hash() != hash)
        finish("FAIL_RECORDER");

    ulp_recorder_hash = hash;
    ulp_park_start = (uintptr_t)p4_lp_park_start;
    ulp_park_end = (uintptr_t)p4_lp_park_end;
    cpu_utility_ll_enable_debug(0);
    cpu_utility_ll_enable_record(0);
    p4_lp_fence();
    if (ulp_lp_core_run(&config) != ESP_OK)
        finish("FAIL_START");
    for (unsigned int attempt = 0; attempt < 200; ++attempt) {
        if (*(volatile uint32_t *)&ulp_phase == P4_LP_READY)
            break;
        esp_rom_delay_us(1000);
    }
    if (*(volatile uint32_t *)&ulp_phase != P4_LP_READY)
        finish("FAIL_READY");
    esp_rom_printf("P4LP ARM park=%08" PRIx32 "-%08" PRIx32 " fr=%08" PRIx32 "\n",
                   ulp_park_start, ulp_park_end, hash);
    esp_rom_output_tx_wait_idle(0);
    wdt_hal_context_t wdt = RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_write_protect_disable(&wdt);
    wdt_hal_config_stage(&wdt, WDT_STAGE0, P4_RWDT_TICKS, WDT_STAGE_ACTION_RESET_SYSTEM);
    wdt_hal_config_stage(&wdt, WDT_STAGE1, 0, WDT_STAGE_ACTION_OFF);
    wdt_hal_config_stage(&wdt, WDT_STAGE2, 0, WDT_STAGE_ACTION_OFF);
    wdt_hal_config_stage(&wdt, WDT_STAGE3, 0, WDT_STAGE_ACTION_OFF);
    wdt_hal_feed(&wdt);
    wdt_hal_enable(&wdt);
    wdt_hal_write_protect_enable(&wdt);
    park_cpu0();
}
