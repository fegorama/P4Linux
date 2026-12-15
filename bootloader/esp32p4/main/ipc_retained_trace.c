/* SPDX-License-Identifier: GPL-2.0-only */
#include "ipc_retained_trace.h"

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "p4linux/p4fr_core.h"
#include "rwdt_apb_recovery.h"

#ifdef P4_IPC_CPU_TRACE_RECOVERY
#include "hal/cache_hal.h"
#include "heap_memory_layout.h"
#include "p4_mmio.h"
#include "p4linux/p4_ipc_cpu_trace_abi.h"

SOC_RESERVE_MEMORY_REGION(P4_IPC_CPU_TRACE_BASE, P4_IPC_CPU_TRACE_END, linux_cpu_trace)
_Static_assert(sizeof(struct p4_ipc_cpu_trace_header) == P4_IPC_CPU_TRACE_HEADER_SIZE,
               "Unexpected Linux CPU TRACE header layout");

static bool p4_ipc_export_cpu_trace(void)
{
    const volatile struct p4_ipc_cpu_trace_header *header =
        (const volatile void *)(uintptr_t)P4_IPC_CPU_TRACE_BASE;
    const volatile uint32_t *words = (const volatile uint32_t *)header;

    if (!cache_hal_invalidate_addr(P4_IPC_CPU_TRACE_BASE, P4_IPC_CPU_TRACE_HEADER_SIZE))
        return false;
    p4_mmio_fence();

    const uint32_t magic = header->magic;
    if (magic != P4_IPC_CPU_TRACE_MAGIC && magic != P4_IPC_CPU_TRACE_ACTIVE) {
        esp_rom_printf("[P4IPCT] No committed capture\n");
        return true;
    }
    const uint32_t capacity = magic == P4_IPC_CPU_TRACE_ACTIVE ?
                              P4_IPC_CPU_TRACE_ACTIVE_CAPACITY : P4_IPC_CPU_TRACE_CAPACITY;
    if (header->phys != P4_IPC_CPU_TRACE_DATA ||
        header->capacity != capacity ||
        header->cursor < header->phys || header->cursor >= header->phys + capacity ||
        (header->cursor & 3U) ||
        (magic == P4_IPC_CPU_TRACE_MAGIC &&
         (header->cursor == header->phys || (header->fifo & 7U) != 1U ||
          (header->interrupts & 3U)))) {
        esp_rom_printf("[P4IPCT] Invalid capture header\n");
        return true;
    }

    if (!cache_hal_invalidate_addr(P4_IPC_CPU_TRACE_DATA, capacity))
        return false;
    p4_mmio_fence();
    const uint32_t size = P4_IPC_CPU_TRACE_HEADER_SIZE + capacity;
    esp_rom_printf("[P4IPCT] BEGIN %u\n", size);
    for (unsigned int offset = 0; offset < size / sizeof(*words); offset += 4) {
        esp_rom_printf("[P4IPCT] %04x %08x %08x %08x %08x\n",
                       (unsigned int)(offset * sizeof(*words)),
                       (unsigned int)words[offset], (unsigned int)words[offset + 1],
                       (unsigned int)words[offset + 2], (unsigned int)words[offset + 3]);
    }
    esp_rom_printf("[P4IPCT] END\n");
    return true;
}
#endif

#ifndef P4_IPC_LP_OBSERVER
RTC_NOINIT_ATTR
static volatile struct p4fr_buffer ipc_recorder
    __attribute__((aligned(P4FR_ALIGNMENT)));
#endif

void __real_esp_clk_init(void);

void __wrap_esp_clk_init(void)
{
    bool restore_gate = p4_rwdt_apb_recover();

    __real_esp_clk_init();
    p4_rwdt_apb_restore(restore_gate);
}

bool IRAM_ATTR p4_ipc_export_retained(uint32_t saved_pc)
{
#ifdef P4_IPC_LP_OBSERVER
    /* The LP profile reserves the recorder below the SDK's LP program. */
    const volatile struct p4fr_buffer *recorder = (const volatile void *)P4FR_BASE;
#else
    const volatile struct p4fr_buffer *recorder = &ipc_recorder;
#endif
    const volatile uint32_t *words = (const volatile uint32_t *)recorder;
    unsigned int offset;

    esp_rom_printf("[P4IPC] Reset reason=%u saved_pc=0x%08x\n",
                   (unsigned int)esp_rom_get_reset_reason(0),
                   (unsigned int)saved_pc);

    if ((uintptr_t)recorder != P4FR_BASE)
        return false;
#ifdef P4_IPC_CPU_TRACE_RECOVERY
    if (esp_rom_get_reset_reason(0) == RESET_REASON_CORE_RWDT && !p4_ipc_export_cpu_trace())
        return false;
#endif
    if (!p4fr_header_valid(recorder)) {
        esp_rom_printf("[P4IPC] No valid retained header\n");
        return true;
    }

    /* Serialize four little-endian 32-bit words per line. */
    esp_rom_printf("[P4IPC] BEGIN %u\n", (unsigned int)sizeof(*recorder));
    for (offset = 0; offset < P4FR_SIZE / sizeof(*words); offset += 4) {
        esp_rom_printf("[P4IPC] %04x %08x %08x %08x %08x\n",
                       (unsigned int)(offset * sizeof(*words)),
                       (unsigned int)words[offset],
                       (unsigned int)words[offset + 1],
                       (unsigned int)words[offset + 2],
                       (unsigned int)words[offset + 3]);
    }
    esp_rom_printf("[P4IPC] END\n");
    return true;
}
