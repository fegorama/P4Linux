#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_rom_uart.h"
#include "hal/wdt_hal.h"
#include "esp_private/system_internal.h"

#include "p4_retention.h"

RTC_NOINIT_ATTR
static volatile p4_retention_block_t retention_block
    __attribute__((aligned(P4_RETENTION_ALIGNMENT)));

static inline void retention_fence(void)
{
    __asm__ volatile("fence rw, rw" ::: "memory");
}

static uint32_t retention_crc32(
    const volatile void *data,
    size_t size)
{
    const volatile uint8_t *p = data;
    uint32_t crc = 0xffffffffU;

    while (size--) {
        crc ^= *p++;

        for (unsigned int bit = 0; bit < 8; bit++) {
            uint32_t mask = 0U - (crc & 1U);

            crc = (crc >> 1) ^
                  (0xedb88320U & mask);
        }
    }

    return ~crc;
}

static uint32_t retention_header_crc(void)
{
    p4_retention_header_t header;

    const volatile uint8_t *src =
        (const volatile uint8_t *)&retention_block.header;

    uint8_t *dst = (uint8_t *)&header;

    for (size_t i = 0; i < sizeof(header); i++)
        dst[i] = src[i];

    header.header_crc = 0;

    return retention_crc32(&header, sizeof(header));
}

static uint32_t retention_pattern(
    uint32_t index,
    uint32_t generation)
{
    uint32_t value =
        0x9e3779b9U * (index + 1U);

    value ^= generation * 0x85ebca6bU;
    value ^= value >> 16;
    value *= 0x7feb352dU;
    value ^= value >> 15;

    return value;
}

static bool retention_validate(void)
{
    uint32_t crc;

    retention_fence();

    if (retention_block.header.magic !=
        P4_RETENTION_MAGIC)
        return false;

    if (retention_block.header.version !=
        P4_RETENTION_VERSION)
        return false;

    if (retention_block.header.size !=
        P4_RETENTION_SIZE)
        return false;

    crc = retention_header_crc();

    if (crc != retention_block.header.header_crc)
        return false;

    crc = retention_crc32(
        retention_block.payload,
        sizeof(retention_block.payload)
    );

    if (crc != retention_block.header.payload_crc)
        return false;

    for (uint32_t i = 0;
         i < P4_RETENTION_WORDS;
         i++) {

        if (retention_block.payload[i] !=
            retention_pattern(
                i,
                retention_block.header.generation))
            return false;
    }

    return true;
}

static void retention_initialize(uint32_t generation)
{
    /*
     * Invalidate previous record before modifying it.
     */
    retention_block.header.magic = 0;

    retention_fence();

    retention_block.header.version =
        P4_RETENTION_VERSION;

    retention_block.header.size =
        P4_RETENTION_SIZE;

    retention_block.header.generation =
        generation;

    retention_block.header.header_crc = 0;

    for (unsigned int i = 0; i < 10; i++)
        retention_block.header.reserved[i] = 0;

    for (uint32_t i = 0;
         i < P4_RETENTION_WORDS;
         i++) {

        retention_block.payload[i] =
            retention_pattern(i, generation);
    }

    retention_fence();

    retention_block.header.payload_crc =
        retention_crc32(
            retention_block.payload,
            sizeof(retention_block.payload)
        );

    /*
     * Commit magic and header checksum.
     */
    retention_block.header.magic =
        P4_RETENTION_MAGIC;

    retention_block.header.header_crc =
        retention_header_crc();

    retention_fence();
}

static void retention_dump(void)
{
    esp_rom_printf(
        "[RET] Address    : 0x%08x\n",
        (uint32_t)(uintptr_t)&retention_block
    );

    esp_rom_printf(
        "[RET] Size       : %u bytes\n",
        (unsigned int)sizeof(retention_block)
    );

    esp_rom_printf(
        "[RET] Magic      : 0x%08x\n",
        retention_block.header.magic
    );

    esp_rom_printf(
        "[RET] Generation : %u\n",
        retention_block.header.generation
    );

    esp_rom_printf(
        "[RET] Payload CRC: 0x%08x\n",
        retention_block.header.payload_crc
    );

    esp_rom_printf(
        "[RET] Header CRC : 0x%08x\n",
        retention_block.header.header_crc
    );
}


/*
 * DEBUG43: Interactive LP RAM retention diagnostics.
 *
 * No RTOS, interrupts, dynamic allocation or automatic reset.
 */

static void retention_help(void)
{
    esp_rom_printf(
        "\n[RET] Available commands:\n"
        "  h - Help\n"
        "  d - Dump retained header\n"
        "  v - Validate retained block\n"
        "  n - Generate new pattern\n"
        "  s - Software restart (noos)\n"
        "  c - Software CPU0 reset\n"
        "  w - RWDT system reset\n"
        "  r - RWDT CPU reset\n"
    );
}

static void retention_report(void)
{
    retention_dump();

    if (retention_validate()) {
        esp_rom_printf(
            "[RET] RETAINED DATA VALID\n"
        );

        esp_rom_printf(
            "[RET] Generation preserved: %u\n",
            retention_block.header.generation
        );

        esp_rom_printf("[RET] RETENTION PASS\n");
    } else {
        esp_rom_printf(
            "[RET] RETAINED DATA INVALID\n"
        );
    }
}

static void retention_new_pattern(void)
{
    uint32_t generation = 1;

    if (retention_validate()) {
        generation =
            retention_block.header.generation + 1U;

        if (generation == 0)
            generation = 1;
    }

    retention_initialize(generation);

    if (!retention_validate()) {
        esp_rom_printf("[RET01/02] FAIL\n");
        return;
    }

    esp_rom_printf("[RET01] RW PASS\n");
    esp_rom_printf("[RET02] CRC32 PASS\n");

    retention_dump();
}

static void retention_watchdog_reset(
    wdt_stage_action_t action)
{
    wdt_hal_context_t ctx;

    /*
     * Timeout expressed in RTC slow-clock ticks.
     * Actual duration depends on clock frequency.
     */
    const uint32_t timeout_ticks = 1500000U;

    if (!retention_validate()) {
        esp_rom_printf(
            "[RET] Reset refused: invalid pattern\n"
        );
        return;
    }

    retention_dump();

    esp_rom_printf(
        "[RET] Arming RWDT: action=%u ticks=%u\n",
        (unsigned int)action,
        timeout_ticks
    );

    esp_rom_delay_us(100000);

    wdt_hal_init(&ctx, WDT_RWDT, 0, false);

    wdt_hal_write_protect_disable(&ctx);

    wdt_hal_disable(&ctx);

    wdt_hal_set_flashboot_en(&ctx, false);

    wdt_hal_config_stage(
        &ctx, WDT_STAGE0,
        timeout_ticks, action
    );

    wdt_hal_config_stage(
        &ctx, WDT_STAGE1,
        0, WDT_STAGE_ACTION_OFF
    );

    wdt_hal_config_stage(
        &ctx, WDT_STAGE2,
        0, WDT_STAGE_ACTION_OFF
    );

    wdt_hal_config_stage(
        &ctx, WDT_STAGE3,
        0, WDT_STAGE_ACTION_OFF
    );

    if (action == WDT_STAGE_ACTION_RESET_CPU) {
        rwdt_ll_set_procpu_reset_en(
            ctx.rwdt_dev, true
        );

        rwdt_ll_set_appcpu_reset_en(
            ctx.rwdt_dev, false
        );
    }

    retention_fence();

    wdt_hal_enable(&ctx);

    wdt_hal_write_protect_enable(&ctx);

    retention_fence();

    /*
     * Deliberately do not feed the watchdog.
     * MIE remains disabled.
     */
    for (;;)
        __asm__ volatile("nop");
}

static void retention_command_loop(void)
    __attribute__((noreturn));

static void retention_command_loop(void)
{
    uint8_t c;

    retention_help();

    for (;;) {
        if (esp_rom_output_rx_one_char(&c) != 0) {
            esp_rom_delay_us(1000);
            continue;
        }

        switch (c) {
        case '\r':
        case '\n':
            break;

        case 'h':
            retention_help();
            break;

        case 'd':
            retention_dump();
            break;

        case 'v':
            retention_report();
            break;

        case 'n':
            retention_new_pattern();
            break;

        case 's':
            if (!retention_validate()) {
                esp_rom_printf(
                    "[RET] Invalid pattern\n"
                );
                break;
            }

            retention_dump();

            esp_rom_printf(
                "[RET03] Software restart\n"
            );

            esp_rom_delay_us(100000);
            retention_fence();
            esp_restart_noos();
            break;

        case 'c':
            if (!retention_validate()) {
                esp_rom_printf(
                    "[RET] Invalid pattern\n"
                );
                break;
            }

            retention_dump();

            esp_rom_printf(
                "[RET] Software CPU0 reset\n"
            );

            esp_rom_delay_us(100000);
            retention_fence();
            esp_rom_software_reset_cpu(0);

            for (;;)
                __asm__ volatile("nop");

        case 'w':
            retention_watchdog_reset(
                WDT_STAGE_ACTION_RESET_SYSTEM
            );
            break;

        case 'r':
            retention_watchdog_reset(
                WDT_STAGE_ACTION_RESET_CPU
            );
            break;

        default:
            esp_rom_printf(
                "[RET] Unknown command\n"
            );
            break;
        }
    }
}

void IRAM_ATTR p4_retention_test(void)
{
    __asm__ volatile(
        "csrci mstatus, 8" ::: "memory"
    );

    esp_rom_printf(
        "\nP4Linux LP RAM retention diagnostics\n"
    );

    esp_rom_printf(
        "[RET] Reset reason: %u\n",
        (unsigned int)esp_rom_get_reset_reason(0)
    );

    retention_report();

    /*
     * Never overwrite retained evidence automatically.
     * Wait for an explicit UART command.
     */
    retention_command_loop();
}
