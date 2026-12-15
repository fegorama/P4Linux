#include "p4_retention.h"
#include "p4_flight_recorder.h"

#ifdef P4_IPC_RETAINED_TRACE
#include "ipc_retained_trace.h"
#endif
#ifdef P4_IPC_LP_OBSERVER
#include "ipc_lp_observer.h"
#endif

#ifdef P4_FLASH_RWDT_BOOT_TRACE
void p4_flash_rwdt_trace_bsp_entry(void);
#endif

/*
 * P4Linux Loader v0.2.0
 *
 * Target: Espressif ESP32-P4
 * Architecture: RISC-V RV32
 *
 * Native Linux bootloader.
 * No FreeRTOS scheduler execution.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_psram.h"
#include "esp_private/esp_psram_extram.h"

#include "hal/cache_hal.h"
#include "hal/wdt_hal.h"
#include "soc/soc.h"

#include "p4_trap.h"
#include "p4_atomic.h"
#include "p4_clic.h"
#include "p4_systimer.h"
#include "p4_pmp.h"
#include "p4_user.h"
#ifdef P4_CPU_TRACE_RWDT_TEST
#include "p4_cpu_trace.h"
#include "rwdt_apb_recovery.h"

void __real_esp_clk_init(void);

void __wrap_esp_clk_init(void)
{
    bool restore_gate = p4_rwdt_apb_recover();

    __real_esp_clk_init();
    p4_rwdt_apb_restore(restore_gate);
}
#endif
#include "p4_flash.h"
#include "p4_image.h"
#include "p4_linux.h"
#include "p4_handoff.h"

#define LOADER_VERSION "0.12.0"

#ifndef P4_LINUX_BOOT
#define P4_LINUX_BOOT 0
#endif

#ifndef P4_LINUX_ENTER
#define P4_LINUX_ENTER 0
#endif

#define P4_PSRAM_BASE 0x48000000U
#define P4_PSRAM_SIZE 0x02000000U

#define PSRAM_LOW       SOC_EXTRAM_LOW
#define PSRAM_HIGH      SOC_EXTRAM_HIGH
#define SCAN_STEP       4096U

#define CACHE_LINE_SIZE 64U
#define TEST_SIZE       4096U
#define TEST_WORDS      (TEST_SIZE / sizeof(uint32_t))

#define RV32_ADD_A0     0x00B50533U
#define RV32_SUB_A0     0x40B50533U
#define RV32_RET        0x00008067U
#define RV32_NOP        0x00000013U

#define READ_CSR(reg)                         \
    ({                                        \
        uint32_t value;                       \
        __asm__ volatile (                    \
            "csrr %0, " #reg                  \
            : "=r"(value));                   \
        value;                                \
    })

/*
 * Reserved PSRAM memory.
 * No heap allocation required.
 */
#if !P4_LINUX_BOOT

EXT_RAM_BSS_ATTR
static volatile uint32_t psram_test_area[TEST_WORDS]
    __attribute__((aligned(128)));

/*
 * Reserved experimental user address space.
 */
EXT_RAM_BSS_ATTR
static uint8_t user_code[P4_PMP_USER_REGION_SIZE]
    __attribute__((aligned(P4_PMP_USER_REGION_SIZE)));

EXT_RAM_BSS_ATTR
static uint8_t user_data[P4_PMP_USER_REGION_SIZE]
    __attribute__((aligned(P4_PMP_USER_REGION_SIZE)));

#endif

typedef int (*rv32_test_fn_t)(int, int);

static void IRAM_ATTR __attribute__((noreturn))
loader_halt(void)
{
    __asm__ volatile (
        "csrci mstatus, 8"
        ::: "memory"
    );

    for (;;) {
        __asm__ volatile("wfi");
    }
}

static void IRAM_ATTR loader_fail(const char *reason)
{
    esp_rom_printf("[ERROR] %s\n", reason);
    esp_rom_printf("[TEST] FAILED\n");

    loader_halt();
}

static void IRAM_ATTR loader_disable_watchdog(void)
{
    wdt_hal_context_t rtc_wdt_ctx =
        RWDT_HAL_CONTEXT_DEFAULT();

    wdt_hal_write_protect_disable(&rtc_wdt_ctx);
    wdt_hal_disable(&rtc_wdt_ctx);
#ifdef P4_IPC_RETAINED_TRACE
    wdt_hal_set_flashboot_en(&rtc_wdt_ctx, false);
#endif
    wdt_hal_write_protect_enable(&rtc_wdt_ctx);

    esp_rom_printf("[WDT] RTC watchdog disabled\n");
}

static void IRAM_ATTR loader_banner(void)
{
    esp_rom_printf(
        "\n"
        "====================================\n"
        " P4Linux Loader v" LOADER_VERSION "\n"
        "====================================\n"
        "\n"
        "Target       : ESP32-P4\n"
        "Architecture : RISC-V RV32\n"
        "Runtime      : Bare metal\n"
        "Linux target : 6.18 NOMMU\n"
        "\n"
    );
}

static void IRAM_ATTR loader_cpu_info(void)
{
    esp_rom_printf("[CPU] mhartid  : 0x%08x\n",
                   READ_CSR(mhartid));

    esp_rom_printf("[CPU] misa     : 0x%08x\n",
                   READ_CSR(misa));

    esp_rom_printf("[CPU] mvendorid: 0x%08x\n",
                   READ_CSR(mvendorid));

    esp_rom_printf("[CPU] marchid  : 0x%08x\n",
                   READ_CSR(marchid));

    esp_rom_printf("[CPU] mimpid   : 0x%08x\n",
                   READ_CSR(mimpid));

    esp_rom_printf("[CPU] mstatus  : 0x%08x\n",
                   READ_CSR(mstatus));

    esp_rom_printf("[CPU] mtvec    : 0x%08x\n",
                   READ_CSR(mtvec));

    esp_rom_printf("[CPU] mie      : 0x%08x\n",
                   READ_CSR(mie));

    esp_rom_printf("[CPU] mip      : 0x%08x\n",
                   READ_CSR(mip));
}

static bool IRAM_ATTR loader_psram_detect(void)
{
    if (!esp_psram_is_initialized()) {
        return false;
    }

    size_t size = esp_psram_get_size();

    if (size == 0) {
        return false;
    }

    esp_rom_printf(
        "[PSRAM-01] Detected %u bytes (%u MiB)\n",
        (unsigned int)size,
        (unsigned int)(size / (1024U * 1024U))
    );

    return true;
}

static bool IRAM_ATTR loader_psram_mapping(void)
{
    if (esp_psram_get_size() != P4_PSRAM_SIZE)
        return false;

    for (uintptr_t offset = 0;
         offset < P4_PSRAM_SIZE;
         offset += SCAN_STEP) {

        uintptr_t address = P4_PSRAM_BASE + offset;

        if (!esp_psram_check_ptr_addr(
                (const void *)address)) {

            esp_rom_printf(
                "[PSRAM] Unmapped page: 0x%08x\n",
                (uint32_t)address
            );

            return false;
        }
    }

    if (!esp_psram_check_ptr_addr(
            (const void *)(P4_PSRAM_BASE +
                           P4_PSRAM_SIZE - 1U)))
        return false;

    esp_rom_printf(
        "[PSRAM-02] Base: 0x%08x\n",
        P4_PSRAM_BASE
    );

    esp_rom_printf(
        "[PSRAM-02] End:  0x%08x\n",
        P4_PSRAM_BASE + P4_PSRAM_SIZE - 1U
    );

    esp_rom_printf(
        "[PSRAM-02] All %u pages mapped\n",
        P4_PSRAM_SIZE / SCAN_STEP
    );

    return true;
}

#if !P4_LINUX_BOOT
static bool IRAM_ATTR loader_cache_sync(
    uintptr_t address,
    size_t size)
{
    if ((address % CACHE_LINE_SIZE) != 0 ||
        (size % CACHE_LINE_SIZE) != 0) {
        return false;
    }

    __asm__ volatile("fence rw, rw" ::: "memory");

    if (!cache_hal_writeback_addr(
            (uint32_t)address, size)) {
        return false;
    }

    __asm__ volatile("fence rw, rw" ::: "memory");

    if (!cache_hal_invalidate_addr(
            (uint32_t)address, size)) {
        return false;
    }

    __asm__ volatile("fence rw, rw" ::: "memory");
    __asm__ volatile("fence.i" ::: "memory");

    return true;
}
#endif

#if !P4_LINUX_BOOT
static bool IRAM_ATTR loader_psram_rw_test(void)
{
    static const uint32_t patterns[] = {
        0x00000000U,
        0xFFFFFFFFU,
        0xAAAAAAAAU,
        0x55555555U,
        0x12345678U,
        0xDEADBEEFU
    };

    for (size_t p = 0;
         p < sizeof(patterns) / sizeof(patterns[0]);
         p++) {

        for (size_t i = 0; i < TEST_WORDS; i++) {
            psram_test_area[i] =
                patterns[p] ^ (uint32_t)i;
        }

        if (!loader_cache_sync(
                (uintptr_t)psram_test_area,
                TEST_SIZE)) {
            return false;
        }

        for (size_t i = 0; i < TEST_WORDS; i++) {

            uint32_t expected =
                patterns[p] ^ (uint32_t)i;

            uint32_t actual = psram_test_area[i];

            if (actual != expected) {
                esp_rom_printf(
                    "[PSRAM-03] Error at word %u\n",
                    (unsigned int)i
                );

                return false;
            }
        }
    }

    esp_rom_printf("[PSRAM-03] Read/write OK\n");

    return true;
}

static bool IRAM_ATTR loader_psram_exec_test(void)
{
    for (size_t i = 0;
         i < CACHE_LINE_SIZE / sizeof(uint32_t);
         i++) {
        psram_test_area[i] = RV32_NOP;
    }

    psram_test_area[0] = RV32_ADD_A0;
    psram_test_area[1] = RV32_RET;

    if (!loader_cache_sync(
            (uintptr_t)psram_test_area,
            CACHE_LINE_SIZE)) {
        return false;
    }

    esp_rom_printf(
        "[PSRAM-04] Cache synchronization OK\n"
    );

    rv32_test_fn_t execute =
        (rv32_test_fn_t)(uintptr_t)psram_test_area;

    esp_rom_printf(
        "[PSRAM-05] Executing code at 0x%08x\n",
        (uint32_t)(uintptr_t)psram_test_area
    );

    int result = execute(20, 22);

    esp_rom_printf(
        "[PSRAM-05] ADD(20,22) = %d\n",
        result
    );

    if (result != 42) {
        return false;
    }

    /*
     * Replace the ADD instruction with SUB.
     * Execute again at the same address.
     */
    psram_test_area[0] = RV32_SUB_A0;

    if (!loader_cache_sync(
            (uintptr_t)psram_test_area,
            CACHE_LINE_SIZE)) {
        return false;
    }

    result = execute(20, 22);

    esp_rom_printf(
        "[PSRAM-06] SUB(20,22) = %d\n",
        result
    );

    return result == -2;
}

static void IRAM_ATTR loader_pmp_dump(void)
{
    esp_rom_printf("[PSRAM-07] PMP registers\n");

    esp_rom_printf("  pmpcfg0   : 0x%08x\n",
                   READ_CSR(pmpcfg0));
    esp_rom_printf("  pmpcfg1   : 0x%08x\n",
                   READ_CSR(pmpcfg1));
    esp_rom_printf("  pmpcfg2   : 0x%08x\n",
                   READ_CSR(pmpcfg2));
    esp_rom_printf("  pmpcfg3   : 0x%08x\n",
                   READ_CSR(pmpcfg3));

#define DUMP_PMP(n)                           \
    esp_rom_printf("  pmpaddr" #n ": 0x%08x\n", \
                   READ_CSR(pmpaddr##n))

    DUMP_PMP(0);
    DUMP_PMP(1);
    DUMP_PMP(2);
    DUMP_PMP(3);
    DUMP_PMP(4);
    DUMP_PMP(5);
    DUMP_PMP(6);
    DUMP_PMP(7);
    DUMP_PMP(8);
    DUMP_PMP(9);
    DUMP_PMP(10);
    DUMP_PMP(11);
    DUMP_PMP(12);
    DUMP_PMP(13);
    DUMP_PMP(14);
    DUMP_PMP(15);

#undef DUMP_PMP
}

static void IRAM_ATTR loader_user_memory_init(void)
{
    uintptr_t code = (uintptr_t)user_code;
    uintptr_t data = (uintptr_t)user_data;

    esp_rom_printf("\n[USER] Reserved PSRAM regions\n");

    esp_rom_printf(
        "[USER] Code: 0x%08x - 0x%08x\n",
        (uint32_t)code,
        (uint32_t)(code + sizeof(user_code) - 1U)
    );

    esp_rom_printf(
        "[USER] Data: 0x%08x - 0x%08x\n",
        (uint32_t)data,
        (uint32_t)(data + sizeof(user_data) - 1U)
    );

    if (!esp_psram_check_ptr_addr(
            (const void *)code) ||
        !esp_psram_check_ptr_addr(
            (const void *)(code + sizeof(user_code) - 1U)) ||
        !esp_psram_check_ptr_addr(
            (const void *)data) ||
        !esp_psram_check_ptr_addr(
            (const void *)(data + sizeof(user_data) - 1U))) {

        loader_fail("User regions outside PSRAM");
    }

    if ((code & (P4_PMP_USER_REGION_SIZE - 1U)) ||
        (data & (P4_PMP_USER_REGION_SIZE - 1U))) {

        loader_fail("User region alignment failed");
    }

    if (!p4_pmp_configure_user(code, data))
        loader_fail("PMP configuration failed");

    p4_pmp_dump();

    esp_rom_printf("[PMP-04] CSR verification OK\n");
    esp_rom_printf("[PMP] CONFIGURATION SUCCESS\n");
}
#endif

void start_cpu0(void)
    __attribute__((noreturn));

void IRAM_ATTR start_cpu0(void)
{
    __asm__ volatile(
        "csrci mstatus, 8"
        ::: "memory"
    );

#if P4_RETENTION_TEST || P4_FLIGHT_RECORDER_TEST || defined(P4_IPC_RETAINED_TRACE)
    /*
     * DEBUG65: Capture ROM saved PC before loader initialization.
     * Read-only access; do not modify ROM-owned memory.
     */
    const uint32_t rom_saved_pc =
        *(const volatile uint32_t *)(uintptr_t)0x4ff3fff8U;
#endif

#ifdef P4_FLASH_RWDT_BOOT_TRACE
    p4_flash_rwdt_trace_bsp_entry();
#endif
    loader_disable_watchdog();
#ifdef P4_IPC_LP_OBSERVER
    p4_ipc_lp_export();
#endif
#ifdef P4_CPU_TRACE_RWDT_TEST
    const soc_reset_reason_t reset_reason = esp_rom_get_reset_reason(0);
    if (reset_reason == RESET_REASON_CORE_RWDT) {
        p4_cpu_trace_read_after_reset();
        loader_halt();
    }
    if (reset_reason != RESET_REASON_CHIP_POWER_ON)
        loader_fail("Unexpected reset reason in TRACE diagnostic");
#endif
#ifdef P4_IPC_RETAINED_TRACE
    if (!p4_ipc_export_retained(rom_saved_pc))
        loader_fail("IPC recorder layout mismatch");
#endif
    loader_banner();
    loader_cpu_info();

#if P4_RETENTION_TEST
    esp_rom_printf(
        "[PC] ROM saved PC: 0x%08x\n",
        (unsigned int)rom_saved_pc
    );

    p4_retention_test();
#endif

#if P4_FLIGHT_RECORDER_TEST
    esp_rom_printf(
        "[PC] ROM saved PC: 0x%08x\n",
        (unsigned int)rom_saved_pc
    );

    p4_flight_recorder_test();
#endif

    if (!p4_flash_init())
        loader_fail("Flash initialization failed");

    if (!p4_flash_test())
        loader_fail("Flash validation failed");

    if (!loader_psram_detect())
        loader_fail("PSRAM not initialized");

    if (!loader_psram_mapping())
        loader_fail("Invalid PSRAM mapping");

#if P4_LINUX_BOOT

    esp_rom_printf(
        "\n[LOADER] Mode: LINUX\n"
    );

    if (!p4_image_load_all())
        loader_fail("Linux image loading failed");

    if (!p4_linux_validate())
        loader_fail("Native Linux image validation failed");

#ifdef P4_IPC_LP_OBSERVER
    if (!p4_ipc_lp_start())
        loader_fail("IPC LP observer failed to start");
#endif

    esp_rom_printf(
        "[LOADER] Linux images ready in PSRAM\n"
    );

    if (!p4_handoff_prepare())
        loader_fail("Linux handoff preparation failed");

    if (!p4_handoff_validate())
        loader_fail("Linux handoff validation failed");

    esp_rom_printf(
        "[LOADER] Kernel handoff prepared\n"
    );

#if P4_LINUX_ENTER

    esp_rom_printf(
        "\n[BOOT] Entering native Linux kernel\n"
    );

    esp_rom_printf(
        "[BOOT] Hart ID : %u\n",
        P4_HANDOFF_HART_ID
    );

    esp_rom_printf(
        "[BOOT] DTB     : 0x%08x\n",
        P4_HANDOFF_DTB_ADDR
    );

    esp_rom_printf(
        "[BOOT] Entry   : 0x%08x\n",
        P4_HANDOFF_KERNEL_ADDR
    );

    esp_rom_printf(
        "[BOOT] Transferring control to Linux...\n"
    );

    /*
     * Allow the final UART messages to drain.
     */
    esp_rom_delay_us(20000);

    p4_handoff_enter(
        P4_HANDOFF_HART_ID,
        P4_HANDOFF_DTB_ADDR,
        P4_HANDOFF_KERNEL_ADDR
    );

#else

    esp_rom_printf(
        "[LOADER] Kernel handoff not enabled\n"
    );

#endif

#else

    esp_rom_printf(
        "\n[LOADER] Mode: DIAGNOSTIC\n"
    );

    if (!p4_image_test())
        loader_fail("P4IMG validation failed");

    if (!loader_psram_rw_test())
        loader_fail("PSRAM read/write test failed");

    loader_pmp_dump();

    if (!loader_psram_exec_test())
        loader_fail("PSRAM execution test failed");

    p4_trap_init();
    p4_trap_test();

    if (!p4_atomic_test())
        loader_fail("Atomic instruction diagnostics failed");


    p4_clic_init();
    p4_clic_test();

    p4_systimer_init();
    p4_systimer_test();

    p4_systimer_irq_init();
    p4_systimer_irq_test();

    p4_systimer_oneshot_test();

    if (!p4_atomic_irq_test())
        loader_fail("Atomic IRQ diagnostics failed");

    if (!p4_systimer_rearm_test())
        loader_fail("SYSTIMER rearm diagnostics failed");

    if (!p4_atomic_periodic_test())
        loader_fail("Atomic periodic stress failed");



    p4_pmp_test();
    loader_user_memory_init();

    if (!p4_user_test(
            (uintptr_t)user_code,
            (uintptr_t)user_data,
            sizeof(user_code)))
        loader_fail("Native U-mode test failed");

#ifdef P4_CPU_TRACE_RWDT_TEST
    p4_cpu_trace_reset();
    loader_fail("TRACE watchdog did not reset the board");
#endif
#endif

    esp_rom_printf("\n[TEST] SUCCESS\n");

    esp_rom_printf(
        "[LOADER] FreeRTOS scheduler not started\n"
    );

    esp_rom_printf("[LOADER] Halting CPU\n");

    loader_halt();
}

void app_main(void)
{
    loader_fail("Unexpected app_main entry");
}

