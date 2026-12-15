/* SPDX-License-Identifier: Apache-2.0 */
#include "p4_cpu_trace.h"
#include "p4_mmio.h"

#include <stdint.h>
#include <string.h>

#include "esp_attr.h"
#include "hal/cache_hal.h"
#include "esp_rom_sys.h"
#include "soc/soc.h"
#include "soc/hp_sys_clkrst_reg.h"
#include "soc/trace_reg.h"

#ifdef P4_CPU_TRACE_RWDT_TEST
#include "hal/wdt_hal.h"
#endif

#define TRACE_CORE 0
#define TRACE_BUFFER_SIZE 4096U
#define TRACE_DRAIN_POLLS 100U
#define TRACE_DRAIN_STEP_US 10U

#ifdef P4_CPU_TRACE_RWDT_TEST
static __NOINIT_ATTR __attribute__((aligned(CONFIG_CACHE_L1_CACHE_LINE_SIZE)))
    uint8_t trace_buffer[TRACE_BUFFER_SIZE];
#else
static DRAM_DMA_ALIGNED_ATTR uint8_t trace_buffer[TRACE_BUFFER_SIZE];
#endif
static bool trace_started;
static bool trace_stopped;
static uint32_t trace_cursor;
static uint32_t trace_fifo;
static uint32_t trace_interrupts;

#ifdef P4_CPU_TRACE_ACTIVE_TEST
#define TRACE_ACTIVE_MAGIC 0x54324143U
#define TRACE_ACTIVE_FILL 0xa5U

struct trace_active_witness {
    uint32_t magic;
    uint32_t cursor;
    uint32_t fifo;
    uint32_t interrupts;
} __attribute__((aligned(CONFIG_CACHE_L1_CACHE_LINE_SIZE)));

static __NOINIT_ATTR volatile struct trace_active_witness active_witness;
#endif

static void trace_enable_clocks(void)
{
    const uint32_t clocks = HP_SYS_CLKRST_REG_TRACE_CPU_CLK_EN |
                            HP_SYS_CLKRST_REG_TRACE_SYS_CLK_EN;

    p4_mmio_write32(HP_SYS_CLKRST_SOC_CLK_CTRL0_REG,
                    p4_mmio_read32(HP_SYS_CLKRST_SOC_CLK_CTRL0_REG) | clocks);
    p4_mmio_fence();
    p4_mmio_write32(TRACE_CLOCK_GATE_REG(TRACE_CORE), TRACE_CLK_EN);
    p4_mmio_fence();
}

#ifdef P4_CPU_TRACE_FILTER_TEST
static bool trace_configure_window(uintptr_t start_pc, uintptr_t end_pc)
{
    /* Mode 3 with equal iaddr comparators. Notify bypasses qualification. */
    const uint32_t between_matches = 3U << TRACE_MATCH_MODE_S;
    const uint32_t filter = TRACE_FILTER_EN | TRACE_MATCH_COMP;

    if (!start_pc || !end_pc || start_pc == end_pc || ((start_pc | end_pc) & 1U))
        return false;

    p4_mmio_write32(TRACE_FILTER_P_COMPARATOR_MATCH_REG(TRACE_CORE), start_pc);
    p4_mmio_write32(TRACE_FILTER_S_COMPARATOR_MATCH_REG(TRACE_CORE), end_pc);
    p4_mmio_write32(TRACE_FILTER_COMPARATOR_CONTROL_REG(TRACE_CORE), between_matches);
    p4_mmio_write32(TRACE_FILTER_CONTROL_REG(TRACE_CORE), filter);
    p4_mmio_fence();
    return p4_mmio_read32(TRACE_FILTER_P_COMPARATOR_MATCH_REG(TRACE_CORE)) == start_pc &&
           p4_mmio_read32(TRACE_FILTER_S_COMPARATOR_MATCH_REG(TRACE_CORE)) == end_pc &&
           p4_mmio_read32(TRACE_FILTER_COMPARATOR_CONTROL_REG(TRACE_CORE)) == between_matches &&
           p4_mmio_read32(TRACE_FILTER_CONTROL_REG(TRACE_CORE)) == filter;
}

bool p4_cpu_trace_begin(uintptr_t start_pc, uintptr_t end_pc)
#else
bool p4_cpu_trace_begin(void)
#endif
{
    const uintptr_t start = (uintptr_t)trace_buffer;
    const uintptr_t last = start + sizeof(trace_buffer) - sizeof(uint32_t);
    uint32_t config = TRACE_FULL_ADDRESS;
    uint32_t hart;

#ifdef P4_CPU_TRACE_RESET_SIGNAL_TEST
    /* ESP32-P4 v1.3 TRM Section 2.8.1: report the hart reset to TRACE. */
    config |= TRACE_RESET_ENA;
#endif

    __asm__ volatile ("csrr %0, mhartid" : "=r"(hart));
    if (hart != TRACE_CORE || trace_started ||
        start < SOC_DMA_LOW || last >= SOC_DMA_HIGH)
        return false;

#ifdef P4_CPU_TRACE_ACTIVE_TEST
    memset(trace_buffer, TRACE_ACTIVE_FILL, sizeof(trace_buffer));
#else
    memset(trace_buffer, 0, sizeof(trace_buffer));
#endif
    p4_mmio_fence();
    if (!cache_hal_writeback_addr(start, sizeof(trace_buffer)))
        return false;
    p4_mmio_fence();
    if (!cache_hal_invalidate_addr(start, sizeof(trace_buffer)))
        return false;
    p4_mmio_fence();

    /* Only the autonomous CPU0 profile can enable this diagnostic. */
    trace_enable_clocks();
    p4_mmio_write32(TRACE_TRIGGER_REG(TRACE_CORE), TRACE_TRIGGER_OFF);
    p4_mmio_fence();
    if (!(p4_mmio_read32(TRACE_FIFO_STATUS_REG(TRACE_CORE)) & TRACE_FIFO_EMPTY))
        return false;

    /* Linear mode stops at the last writable word. No stall or auto-restart. */
    p4_mmio_write32(TRACE_INTR_ENA_REG(TRACE_CORE), 0);
    p4_mmio_write32(TRACE_INTR_CLR_REG(TRACE_CORE),
                    TRACE_FIFO_OVERFLOW_INTR_CLR | TRACE_MEM_FULL_INTR_CLR);
    p4_mmio_write32(TRACE_CONFIG_REG(TRACE_CORE), config);
    p4_mmio_write32(TRACE_FILTER_CONTROL_REG(TRACE_CORE), 0);
    p4_mmio_write32(TRACE_RESYNC_PROLONGED_REG(TRACE_CORE), 0);
    p4_mmio_write32(TRACE_MEM_START_ADDR_REG(TRACE_CORE), start);
    p4_mmio_write32(TRACE_MEM_END_ADDR_REG(TRACE_CORE), last);
    p4_mmio_write32(TRACE_MEM_ADDR_UPDATE_REG(TRACE_CORE),
                    TRACE_MEM_CURRENT_ADDR_UPDATE);
    p4_mmio_fence();

    if (p4_mmio_read32(TRACE_MEM_START_ADDR_REG(TRACE_CORE)) != start ||
        p4_mmio_read32(TRACE_MEM_END_ADDR_REG(TRACE_CORE)) != last ||
        p4_mmio_read32(TRACE_MEM_CURRENT_ADDR_REG(TRACE_CORE)) != start ||
        p4_mmio_read32(TRACE_CONFIG_REG(TRACE_CORE)) != config)
        return false;

#ifdef P4_CPU_TRACE_FILTER_TEST
    if (!trace_configure_window(start_pc, end_pc))
        return false;
    esp_rom_printf("[P4TRACE-FILTER] primary=%08x secondary=%08x\n",
                   (unsigned int)start_pc, (unsigned int)end_pc);
#endif
    trace_started = true;
    p4_mmio_write32(TRACE_TRIGGER_REG(TRACE_CORE), TRACE_TRIGGER_ON);
    p4_mmio_fence();
    return true;
}

void IRAM_ATTR p4_cpu_trace_stop_at_ecall(void)
{
    if (!trace_started || trace_stopped)
        return;

    p4_mmio_write32(TRACE_TRIGGER_REG(TRACE_CORE), TRACE_TRIGGER_OFF);
    p4_mmio_fence();

    for (unsigned int attempt = 0; attempt < TRACE_DRAIN_POLLS; ++attempt) {
        if (p4_mmio_read32(TRACE_FIFO_STATUS_REG(TRACE_CORE)) & TRACE_FIFO_EMPTY)
            break;
        esp_rom_delay_us(TRACE_DRAIN_STEP_US);
    }

    trace_fifo = p4_mmio_read32(TRACE_FIFO_STATUS_REG(TRACE_CORE));
    trace_interrupts = p4_mmio_read32(TRACE_INTR_RAW_REG(TRACE_CORE));
    trace_cursor = p4_mmio_read32(TRACE_MEM_CURRENT_ADDR_REG(TRACE_CORE));
    trace_stopped = true;
}

static void trace_dump(const char *tag)
{
    esp_rom_printf("%s BEGIN\n", tag);
    for (unsigned int offset = 0; offset < sizeof(trace_buffer); offset += 32U) {
        esp_rom_printf("%s %04x ", tag, offset);
        for (unsigned int byte = 0; byte < 32U; ++byte)
            esp_rom_printf("%02x", (unsigned int)trace_buffer[offset + byte]);
        esp_rom_printf("\n");
    }
    esp_rom_printf("%s END\n", tag);
}

bool p4_cpu_trace_export(void)
{
    const uint32_t start = (uintptr_t)trace_buffer;

    const bool captured_ecall = trace_stopped;
    p4_cpu_trace_stop_at_ecall();
    esp_rom_printf("[P4TRACE] cpu=0 start=%08x capacity=%u cursor=%08x fifo=%08x intr=%08x\n",
                   start, (unsigned int)sizeof(trace_buffer), trace_cursor,
                   trace_fifo, trace_interrupts);

    const uint32_t lost = TRACE_FIFO_OVERFLOW_INTR_RAW | TRACE_MEM_FULL_INTR_RAW;
    if (!captured_ecall || !(trace_fifo & TRACE_FIFO_EMPTY) ||
        (trace_fifo & TRACE_WORK_STATUS_M) || (trace_interrupts & lost) ||
        trace_cursor <= start || trace_cursor >= start + sizeof(trace_buffer) ||
        (trace_cursor - start) % sizeof(uint32_t))
        return false;

    if (!cache_hal_invalidate_addr(start, sizeof(trace_buffer)))
        return false;
    p4_mmio_fence();

    /* Preserve chronological bytes and zero tail for the host decoder. */
    trace_dump("[P4TRACE]");
    return true;
}

#ifdef P4_CPU_TRACE_RWDT_TEST
void p4_cpu_trace_read_after_reset(void)
{
    /* Inspect before starting TRACE or writing any part of the old buffer. */
    trace_enable_clocks();
    const uint32_t start = (uintptr_t)trace_buffer;
    const uint32_t cursor = p4_mmio_read32(TRACE_MEM_CURRENT_ADDR_REG(TRACE_CORE));
    const uint32_t fifo = p4_mmio_read32(TRACE_FIFO_STATUS_REG(TRACE_CORE));
    const uint32_t interrupts = p4_mmio_read32(TRACE_INTR_RAW_REG(TRACE_CORE));
#ifdef P4_CPU_TRACE_RESET_SIGNAL_TEST
    const uint32_t config = p4_mmio_read32(TRACE_CONFIG_REG(TRACE_CORE));
    esp_rom_printf("[P4TRACE-RESET] recovered_config=%08x\n", config);
#endif
    esp_rom_printf("[P4TRACE-RWDT] start=%08x capacity=%u cursor=%08x fifo=%08x intr=%08x\n",
                   start, (unsigned int)sizeof(trace_buffer), cursor, fifo, interrupts);

#ifdef P4_CPU_TRACE_ACTIVE_TEST
    if (cache_hal_invalidate_addr((uintptr_t)&active_witness, sizeof(active_witness))) {
        p4_mmio_fence();
        esp_rom_printf("[P4TRACE-ACTIVE] magic=%08x cursor=%08x fifo=%08x intr=%08x\n",
                       active_witness.magic, active_witness.cursor,
                       active_witness.fifo, active_witness.interrupts);
    }
#endif

    if (cache_hal_invalidate_addr(start, sizeof(trace_buffer))) {
        p4_mmio_fence();
        trace_dump("[P4TRACE-RWDT]");
    } else {
        esp_rom_printf("[P4TRACE-RWDT] Cache invalidate failed\n");
    }
}

static void trace_arm_watchdog(void)
{
    /* Match the standalone Flight Recorder RWDT diagnostic profile. */
    const uint32_t timeout_ticks = 1500000U;
    wdt_hal_context_t ctx;

    esp_rom_delay_us(100000);
    wdt_hal_init(&ctx, WDT_RWDT, 0, false);
    wdt_hal_write_protect_disable(&ctx);
    wdt_hal_disable(&ctx);
    wdt_hal_set_flashboot_en(&ctx, false);
    wdt_hal_config_stage(&ctx, WDT_STAGE0, timeout_ticks, WDT_STAGE_ACTION_RESET_SYSTEM);
    wdt_hal_config_stage(&ctx, WDT_STAGE1, 0, WDT_STAGE_ACTION_OFF);
    wdt_hal_config_stage(&ctx, WDT_STAGE2, 0, WDT_STAGE_ACTION_OFF);
    wdt_hal_config_stage(&ctx, WDT_STAGE3, 0, WDT_STAGE_ACTION_OFF);
    p4_mmio_fence();
    wdt_hal_enable(&ctx);
    wdt_hal_write_protect_enable(&ctx);
    p4_mmio_fence();
}

void p4_cpu_trace_reset(void)
{
    esp_rom_printf("[P4TRACE-RWDT] Arming stopped capture reset\n");
    trace_arm_watchdog();

    /* The reference diagnostic expires in about 22 seconds with this profile. */
    for (unsigned int step = 0; step < 300U; ++step)
        esp_rom_delay_us(100000);
}

#ifdef P4_CPU_TRACE_ACTIVE_TEST
bool p4_cpu_trace_arm_active(void)
{
    active_witness.magic = 0;
    p4_mmio_fence();
    if (!cache_hal_writeback_addr((uintptr_t)&active_witness, sizeof(active_witness)))
        return false;
    esp_rom_printf("[P4TRACE-RWDT] Arming active capture reset\n");
    trace_arm_watchdog();
    return true;
}

void IRAM_ATTR p4_cpu_trace_park_active(void)
{
    /* Witness only. Recovery derives its decode boundary from SRAM bytes. */
    active_witness.cursor = p4_mmio_read32(TRACE_MEM_CURRENT_ADDR_REG(TRACE_CORE));
    active_witness.fifo = p4_mmio_read32(TRACE_FIFO_STATUS_REG(TRACE_CORE));
    active_witness.interrupts = p4_mmio_read32(TRACE_INTR_RAW_REG(TRACE_CORE));
    p4_mmio_fence();
    active_witness.magic = TRACE_ACTIVE_MAGIC;
    p4_mmio_fence();
    if (!cache_hal_writeback_addr((uintptr_t)&active_witness, sizeof(active_witness)))
        return;
    p4_mmio_fence();

    /* Park with interrupts masked until the already armed RWDT resets CPU0. */
    for (unsigned int attempt = 0; attempt < 16U; ++attempt)
        __asm__ volatile ("wfi" ::: "memory");
}
#endif
#endif
