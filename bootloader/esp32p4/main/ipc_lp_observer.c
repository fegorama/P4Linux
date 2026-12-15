/* SPDX-License-Identifier: GPL-2.0-only */
#include "ipc_lp_observer.h"

#include <inttypes.h>
#include <stddef.h>
#include <string.h>

#include "esp32p4/rom/rtc.h"
#include "esp_image_format.h"
#include "esp_rom_sys.h"
#include "hal/cache_hal.h"
#include "hal/cpu_utility_ll.h"
#include "heap_memory_layout.h"
#include "p4linux/p4fr_core.h"
#include "p4linux/p4_ipc_cpu_trace_abi.h"
#include "sdkconfig.h"
#include "soc/hp_sys_clkrst_reg.h"
#include "soc/soc.h"
#include "soc/trace_reg.h"
#include "ulp_lp_core.h"

extern uint32_t _rtc_ulp_memory_start;
extern uint32_t _rtc_reserved_start;
extern const uint8_t lp_image_start[] asm("_binary_ipc_lp_observer_bin_start");
extern const uint8_t lp_image_end[] asm("_binary_ipc_lp_observer_bin_end");
/* The SDK exports the LP object's address as an absolute linker symbol. */
extern volatile struct p4_ipc_lp_state ulp_ipc_lp_state;
SOC_RESERVE_MEMORY_REGION(P4_IPC_CPU_TRACE_BASE, P4_IPC_CPU_TRACE_END, cause_trace)

_Static_assert(sizeof(uintptr_t) == 4, "Expected RV32");
_Static_assert(sizeof(struct p4_ipc_lp_sample) == 28, "Expected seven sample words");
#ifdef CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_IN_CRC
#error "The SDK CRC must exclude the Linux recorder"
#endif

static bool layout_valid(void)
{
    const uintptr_t base = (uintptr_t)&_rtc_ulp_memory_start;
    const uintptr_t end = base + CONFIG_ULP_COPROC_RESERVE_MEM;
    const uintptr_t state = (uintptr_t)&ulp_ipc_lp_state;
    const uintptr_t custom = (uintptr_t)&_rtc_reserved_start +
                             offsetof(rtc_retain_mem_t, custom);

    return custom <= P4FR_BASE && P4FR_BASE + P4FR_SIZE <= custom +
           CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE &&
           base >= P4FR_BASE + P4FR_SIZE && end <= SOC_LP_RAM_HIGH - LP_ROM_DRAM_SIZE &&
           !(state & 3U) && state >= base && state <= end - sizeof(ulp_ipc_lp_state);
}

static bool trace_prepare(void)
{
    const uint32_t clocks = HP_SYS_CLKRST_REG_TRACE_CPU_CLK_EN |
                            HP_SYS_CLKRST_REG_TRACE_SYS_CLK_EN;
    const uint32_t filter = TRACE_FILTER_EN | TRACE_MATCH_ECAUSE;
    const uint32_t cause = 8U << TRACE_MATCH_CHOICE_ECAUSE_S;
    const uint32_t start = P4_IPC_CPU_TRACE_DATA;
    const uint32_t end = P4_IPC_CPU_TRACE_END - sizeof(uint32_t);
    const uint32_t size = P4_IPC_CPU_TRACE_ACTIVE_CAPACITY;

    if (start < SOC_DMA_LOW || end >= SOC_DMA_HIGH)
        return false;
    memset((void *)(uintptr_t)start, 0xa5, size);
    if (!cache_hal_writeback_addr(start, size) || !cache_hal_invalidate_addr(start, size))
        return false;
    REG_SET_BIT(HP_SYS_CLKRST_SOC_CLK_CTRL0_REG, clocks);
    REG_WRITE(TRACE_CLOCK_GATE_REG(0), TRACE_CLK_EN);
    REG_WRITE(TRACE_TRIGGER_REG(0), TRACE_TRIGGER_OFF | TRACE_MEM_LOOP);
    p4_ipc_lp_fence();
    if (!(REG_READ(TRACE_FIFO_STATUS_REG(0)) & TRACE_FIFO_EMPTY))
        return false;
    REG_WRITE(TRACE_INTR_ENA_REG(0), 0);
    REG_WRITE(TRACE_INTR_CLR_REG(0), TRACE_FIFO_OVERFLOW_INTR_CLR | TRACE_MEM_FULL_INTR_CLR);
    REG_WRITE(TRACE_CONFIG_REG(0), TRACE_FULL_ADDRESS);
    REG_WRITE(TRACE_FILTER_COMPARATOR_CONTROL_REG(0), 0);
    REG_WRITE(TRACE_FILTER_MATCH_CONTROL_REG(0), cause);
    REG_WRITE(TRACE_FILTER_CONTROL_REG(0), filter);
    REG_WRITE(TRACE_RESYNC_PROLONGED_REG(0),
              (3U << TRACE_RESYNC_MODE_S) | 16U);
    REG_WRITE(TRACE_MEM_START_ADDR_REG(0), start);
    REG_WRITE(TRACE_MEM_END_ADDR_REG(0), end);
    REG_WRITE(TRACE_MEM_ADDR_UPDATE_REG(0), TRACE_MEM_CURRENT_ADDR_UPDATE);
    p4_ipc_lp_fence();
    return REG_READ(TRACE_MEM_START_ADDR_REG(0)) == start &&
           REG_READ(TRACE_MEM_END_ADDR_REG(0)) == end &&
           REG_READ(TRACE_MEM_CURRENT_ADDR_REG(0)) == start &&
           (REG_READ(TRACE_TRIGGER_REG(0)) & TRACE_MEM_LOOP) &&
           REG_READ(TRACE_FILTER_CONTROL_REG(0)) == filter &&
           REG_READ(TRACE_FILTER_MATCH_CONTROL_REG(0)) == cause &&
           REG_READ(TRACE_RESYNC_PROLONGED_REG(0)) ==
               ((3U << TRACE_RESYNC_MODE_S) | 16U);
}

static void trace_export(void)
{
    const volatile uint32_t *buffer = (const volatile void *)P4_IPC_CPU_TRACE_DATA;
    const uint32_t cursor = ulp_ipc_lp_state.trace_cursor;
    const uint32_t start = P4_IPC_CPU_TRACE_DATA;
    const uint32_t fifo = ulp_ipc_lp_state.trace_fifo;
    const uint32_t interrupts = ulp_ipc_lp_state.trace_interrupts;
    const uint32_t size = P4_IPC_CPU_TRACE_ACTIVE_CAPACITY;
    const uint32_t wraps = ulp_ipc_lp_state.trace_wraps;
    uint32_t hash = UINT32_C(2166136261);

    esp_rom_printf("[P4ECAUSE] BEGIN start=%08" PRIx32 " cursor=%08" PRIx32
                   " fifo=%08" PRIx32 " intr=%08" PRIx32 " seq=%" PRIu32
                   " pc=%08" PRIx32 " hash=%08" PRIx32 " wraps=%" PRIu32 "\n", start, cursor,
                   fifo, interrupts, ulp_ipc_lp_state.trace_sequence,
                   ulp_ipc_lp_state.trace_pc, ulp_ipc_lp_state.trace_hash, wraps);
    esp_rom_printf("[P4ECAUSE] START event=%" PRIu32 " commit=%08" PRIx32
                   " cursor=%08" PRIx32 "\n",
                   ulp_ipc_lp_state.trace_start_event,
                   ulp_ipc_lp_state.trace_start_commit,
                   ulp_ipc_lp_state.trace_start_cursor);
    esp_rom_printf("[P4ECAUSE] ORDER expected=%08" PRIx32
                   " pid=%" PRIu32 " before=%" PRIu32 "/%" PRIu32
                   " after=%" PRIu32 "/%" PRIu32 "\n",
                   ulp_ipc_lp_state.producer_expected,
                   ulp_ipc_lp_state.producer_pid,
                   ulp_ipc_lp_state.producer_entered_before,
                   ulp_ipc_lp_state.producer_returned_before,
                   ulp_ipc_lp_state.producer_entered_after,
                   ulp_ipc_lp_state.producer_returned_after);
    esp_rom_printf("[P4ECAUSE] STOP event=%" PRIu32 " commit=%08" PRIx32 "\n",
                   ulp_ipc_lp_state.trace_stop_event, ulp_ipc_lp_state.trace_stop_commit);
    esp_rom_printf("[P4ECAUSE] REASON value=%" PRIu32 " deadline=%" PRIu32 "\n",
                   ulp_ipc_lp_state.trace_stop_reason,
                   (uint32_t)P4_IPC_LP_DEADLINE_SEQUENCE);
    esp_rom_printf("[P4ECAUSE] STABLE count=%" PRIu32 " required=%" PRIu32
                   " expected=%08" PRIx32 "\n",
                   ulp_ipc_lp_state.trace_stable_count,
                   (uint32_t)P4_IPC_LP_STABLE_SAMPLES,
                   ulp_ipc_lp_state.producer_expected);
    const bool stop_valid =
        (ulp_ipc_lp_state.trace_stop_reason == P4_IPC_LP_STOP_EVENT &&
         ulp_ipc_lp_state.trace_stop_event && ulp_ipc_lp_state.trace_stop_commit) ||
        (ulp_ipc_lp_state.trace_stop_reason == P4_IPC_LP_STOP_DEADLINE &&
         !ulp_ipc_lp_state.trace_stop_event && !ulp_ipc_lp_state.trace_stop_commit &&
         ulp_ipc_lp_state.trace_sequence >= P4_IPC_LP_DEADLINE_SEQUENCE) ||
        (ulp_ipc_lp_state.trace_stop_reason == P4_IPC_LP_STOP_STABLE &&
         !ulp_ipc_lp_state.trace_stop_event && !ulp_ipc_lp_state.trace_stop_commit &&
         ulp_ipc_lp_state.trace_stable_count >= P4_IPC_LP_STABLE_SAMPLES &&
         ulp_ipc_lp_state.trace_pc == ulp_ipc_lp_state.producer_expected);
    if (!ulp_ipc_lp_state.trace_sequence || !ulp_ipc_lp_state.trace_start_event ||
        !stop_valid ||
        cursor < start || cursor >= P4_IPC_CPU_TRACE_END ||
        (cursor & 3U) || (interrupts & TRACE_FIFO_OVERFLOW_INTR_RAW) || (fifo & 7U) != TRACE_FIFO_EMPTY ||
        !cache_hal_invalidate_addr(start, P4_IPC_CPU_TRACE_ACTIVE_CAPACITY)) {
        esp_rom_printf("[P4ECAUSE] INVALID\n");
        return;
    }
    p4_ipc_lp_fence();
    for (uint32_t index = 0; index < size / 4; ++index)
        hash = (hash ^ buffer[index]) * UINT32_C(16777619);
    if (hash != ulp_ipc_lp_state.trace_hash) {
        esp_rom_printf("[P4ECAUSE] INVALID\n");
        return;
    }
    for (uint32_t index = 0; index < size / 4; ++index)
        esp_rom_printf("[P4ECAUSE] WORD %08" PRIx32 "\n", buffer[index]);
    esp_rom_printf("[P4ECAUSE] END\n");
}

bool p4_ipc_lp_start(void)
{
    const volatile struct p4fr_buffer *recorder = (const volatile void *)P4FR_BASE;
    ulp_lp_core_cfg_t config = { .wakeup_source = ULP_LP_CORE_WAKEUP_SOURCE_HP_CPU };
    const size_t size = (uintptr_t)lp_image_end - (uintptr_t)lp_image_start;

    /* Each capture uses a fresh hardware reset before Linux starts. */
    if (esp_rom_get_reset_reason(0) != RESET_REASON_CHIP_POWER_ON)
        return true;
    if (!layout_valid() || !trace_prepare() || ulp_lp_core_load_binary(lp_image_start, size) != ESP_OK)
        return false;
    ulp_ipc_lp_state.previous_generation =
        p4fr_header_valid(recorder) ? recorder->header.generation : 0;
    cpu_utility_ll_enable_debug(0);
    cpu_utility_ll_enable_record(0);
    p4_ipc_lp_fence();
    if (ulp_lp_core_run(&config) != ESP_OK)
        return false;
    for (unsigned int attempt = 0; attempt < 200; attempt++) {
        if (ulp_ipc_lp_state.ready == P4_IPC_LP_READY) {
            esp_rom_printf("[P4LP] READY previous=%" PRIu32 "\n",
                           ulp_ipc_lp_state.previous_generation);
            return true;
        }
        esp_rom_delay_us(1000);
    }
    ulp_lp_core_stop();
    return false;
}

void p4_ipc_lp_export(void)
{
    if (esp_rom_get_reset_reason(0) != RESET_REASON_CORE_RWDT || !layout_valid())
        return;

    ulp_lp_core_stop();
    p4_ipc_lp_fence();
    const uint32_t generation = ulp_ipc_lp_state.generation;
    const uint32_t arm_commit = ulp_ipc_lp_state.arm_commit;

    esp_rom_printf("[P4LP] BEGIN generation=%" PRIu32 " arm=%08" PRIx32
                   " ready=%08" PRIx32 " boundary=%08" PRIx32
                   " fault=%08" PRIx32 " value=%08" PRIx32 "\n",
                   generation, arm_commit, ulp_ipc_lp_state.ready,
                   ulp_ipc_lp_state.reset_cause,
                   ulp_ipc_lp_state.fault_cause, ulp_ipc_lp_state.fault_value);
    if (generation && arm_commit && ulp_ipc_lp_state.ready == P4_IPC_LP_READY) {
        for (unsigned int index = 0; index < P4_IPC_LP_SLOTS; index++) {
            const struct p4_ipc_lp_sample sample = ulp_ipc_lp_state.samples[index];

            if (!sample.sequence || sample.sequence > P4_IPC_LP_ATTEMPTS ||
                (sample.sequence - 1U) % P4_IPC_LP_SLOTS != index ||
                sample.commit != p4_ipc_lp_commit(generation, arm_commit, &sample))
                continue;
            esp_rom_printf("[P4LP] %08" PRIx32 " %08" PRIx32 " %08" PRIx32
                           " %08" PRIx32 " %08" PRIx32 " %08" PRIx32 " %08" PRIx32 "\n",
                           sample.sequence, sample.cycle, sample.pc, sample.sp,
                           sample.exception_pc, sample.pc_after, sample.commit);
        }
    }
    esp_rom_printf("[P4LP] END\n");
    trace_export();
}
