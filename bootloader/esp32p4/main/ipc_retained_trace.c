/* SPDX-License-Identifier: GPL-2.0-only */
#include "ipc_retained_trace.h"

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "p4linux/p4fr_core.h"
#include "rwdt_apb_recovery.h"

RTC_NOINIT_ATTR
static volatile struct p4fr_buffer ipc_recorder
    __attribute__((aligned(P4FR_ALIGNMENT)));

void __real_esp_clk_init(void);

void __wrap_esp_clk_init(void)
{
    bool restore_gate = p4_rwdt_apb_recover();

    __real_esp_clk_init();
    p4_rwdt_apb_restore(restore_gate);
}

bool IRAM_ATTR p4_ipc_export_retained(uint32_t saved_pc)
{
    const volatile uint32_t *words = (const volatile uint32_t *)&ipc_recorder;
    unsigned int offset;

    esp_rom_printf("[P4IPC] Reset reason=%u saved_pc=0x%08x\n",
                   (unsigned int)esp_rom_get_reset_reason(0),
                   (unsigned int)saved_pc);

    if ((uintptr_t)&ipc_recorder != P4FR_BASE)
        return false;
    if (!p4fr_header_valid(&ipc_recorder)) {
        esp_rom_printf("[P4IPC] No valid retained header\n");
        return true;
    }

    /* Serialize four little-endian 32-bit words per line. */
    esp_rom_printf("[P4IPC] BEGIN %u\n", (unsigned int)sizeof(ipc_recorder));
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
