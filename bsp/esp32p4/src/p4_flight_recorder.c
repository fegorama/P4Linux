/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * ESP32-P4 Flight Recorder hardware diagnostics.
 */

#include <stdint.h>
#include <stddef.h>

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_rom_uart.h"
#include "hal/wdt_hal.h"

#include "p4_flight_recorder.h"

#if P4_CSR_PROBE_TEST
#include "p4_trap.h"
#include "p4_csr_probe.h"
#endif
#if P4_CYCLE_TEST
#include "p4_cycle.h"
#endif

#include "p4linux/p4fr_core.h"

RTC_NOINIT_ATTR
static volatile struct p4fr_buffer flight_recorder
    __attribute__((aligned(P4FR_ALIGNMENT)));

static struct p4fr_context fr_ctx;

static void fr_halt(void)
    __attribute__((noreturn));

static void fr_halt(void)
{
    for (;;)
        __asm__ __volatile__("nop");
}

static void fr_check(int condition, const char *name)
{
    esp_rom_printf(
        "[P4FR] %s: %s\n",
        name,
        condition ? "PASS" : "FAIL");

    if (!condition)
        fr_halt();
}

static void fr_record_test(uint32_t n)
{
    int rc = p4fr_record(
        &fr_ctx,
        n,
        0,
        P4FR_TEST,
        0x48000000U,
        n,
        ~n
    );

    if (rc != P4FR_OK) {
        esp_rom_printf(
            "[P4FR] Record failed: %d\n", rc);
        fr_halt();
    }
}

static void fr_dump(void)
{
    struct p4fr_event event;
    uint32_t i;
    uint32_t count = 0;
    uint32_t highest = 0;
    uint32_t lowest = 0xffffffffU;

    if (!p4fr_header_valid(&flight_recorder)) {
        esp_rom_printf("[P4FR] Invalid header\n");
        return;
    }

    for (i = 0; i < P4FR_CAPACITY; i++) {
        if (p4fr_read(
                &flight_recorder,
                i,
                &event) != P4FR_OK)
            continue;

        count++;

        if (event.sequence > highest)
            highest = event.sequence;

        if (event.sequence < lowest)
            lowest = event.sequence;
    }

    esp_rom_printf(
        "[P4FR] Generation: %u\n",
        (unsigned int)
        flight_recorder.header.generation);

    esp_rom_printf(
        "[P4FR] Valid events: %u/%u\n",
        (unsigned int)count,
        (unsigned int)P4FR_CAPACITY);

    if (count) {
        esp_rom_printf(
            "[P4FR] Sequence range: %u..%u\n",
            (unsigned int)lowest,
            (unsigned int)highest);
    }
}

static void fr_run_tests(void)
{
    struct p4fr_event event;
    uint32_t generation = 1;
    uint32_t i;

    if (p4fr_header_valid(&flight_recorder)) {
        generation =
            flight_recorder.header.generation + 1U;

        if (!generation)
            generation = 1U;
    }

    fr_check(
        p4fr_format(
            &fr_ctx,
            &flight_recorder,
            generation,
            0) == P4FR_OK,
        "FR02-HW Format");

    fr_record_test(1);

    fr_check(
        p4fr_read(
            &flight_recorder,
            0,
            &event) == P4FR_OK &&
        event.sequence == 1 &&
        event.arg0 == 1 &&
        event.arg1 == ~1U,
        "FR03-HW Single event");

    for (i = 2; i <= P4FR_CAPACITY; i++)
        fr_record_test(i);

    for (i = 0; i < P4FR_CAPACITY; i++) {
        if (p4fr_read(
                &flight_recorder,
                i,
                &event) != P4FR_OK ||
            event.sequence != i + 1U) {
            fr_check(0, "FR04-HW Sequential records");
        }
    }

    fr_check(1, "FR04-HW Sequential records");
    fr_check(1, "FR05-HW Full buffer");

    fr_record_test(253);

    fr_check(
        p4fr_read(
            &flight_recorder,
            0,
            &event) == P4FR_OK &&
        event.sequence == 253,
        "FR06-HW Circular overwrite");

    flight_recorder.events[1].commit = 0;

    __asm__ __volatile__(
        "fence iorw, iorw" ::: "memory");

    flight_recorder.events[1].sequence = 254;

    __asm__ __volatile__(
        "fence iorw, iorw" ::: "memory");

    fr_check(
        p4fr_read(
            &flight_recorder,
            1,
            &event) == P4FR_ERR_EVENT,
        "FR07-HW Interrupted write simulation");

    fr_check(
        p4fr_attach(
            &fr_ctx,
            &flight_recorder) == P4FR_OK &&
        fr_ctx.next_sequence == 254,
        "FR08-HW Context reconstruction");

    fr_record_test(254);

    fr_check(
        p4fr_read(
            &flight_recorder,
            1,
            &event) == P4FR_OK &&
        event.sequence == 254,
        "FR09-HW Resume");

    fr_dump();

    esp_rom_printf(
        "[P4FR] ALL INITIAL HARDWARE TESTS PASSED\n");
}


static inline void fr_fence(void)
{
    __asm__ volatile("fence iorw, iorw" ::: "memory");
}

static uint32_t fr_buffer_crc32(void)
{
    const volatile uint8_t *p =
        (const volatile uint8_t *)&flight_recorder;

    uint32_t crc = 0xffffffffU;

    for (size_t i = 0; i < P4FR_SIZE; i++) {
        crc ^= p[i];

        for (unsigned int bit = 0; bit < 8; bit++) {
            uint32_t mask = 0U - (crc & 1U);

            crc = (crc >> 1) ^
                  (0xedb88320U & mask);
        }
    }

    return ~crc;
}


static uint64_t fr_buffer_fnv1a64(void)
{
    const volatile uint8_t *p =
        (const volatile uint8_t *)&flight_recorder;

    uint64_t hash = UINT64_C(0xcbf29ce484222325);

    fr_fence();

    for (size_t i = 0; i < P4FR_SIZE; i++) {
        hash ^= (uint64_t)p[i];
        hash *= UINT64_C(0x00000100000001b3);
    }

    fr_fence();

    return hash;
}

static void fr_print_fingerprint(void)
{
    uint64_t hash = fr_buffer_fnv1a64();

    esp_rom_printf(
        "[P4FR] Buffer FNV1a64: 0x%08x%08x\n",
        (unsigned int)(hash >> 32),
        (unsigned int)hash
    );
}

static int fr_validate(void)
{
    struct p4fr_event event;
    uint32_t valid = 0;
    uint32_t invalid = 0;
    uint32_t corrupt = 0;

    if (!p4fr_header_valid(&flight_recorder)) {
        esp_rom_printf("[P4FR] Invalid header\n");
        return 0;
    }

    for (uint32_t i = 0; i < P4FR_CAPACITY; i++) {
        if (flight_recorder.events[i].commit == 0) {
            invalid++;
            continue;
        }

        if (p4fr_read(
                &flight_recorder,
                i,
                &event) == P4FR_OK)
            valid++;
        else
            corrupt++;
    }

    fr_dump();

    esp_rom_printf(
        "[P4FR] Valid=%u Invalid=%u Corrupt=%u\n",
        (unsigned int)valid,
        (unsigned int)invalid,
        (unsigned int)corrupt
    );

    esp_rom_printf(
        "[P4FR] Buffer CRC32: 0x%08x\n",
        (unsigned int)fr_buffer_crc32()
    );

    esp_rom_printf(
        "[P4FR] Integrity: %s\n",
        corrupt ? "FAIL" : "PASS"
    );

    fr_print_fingerprint();

    return corrupt == 0;
}

static void fr_watchdog_reset(void)
{
    wdt_hal_context_t ctx;
    const uint32_t timeout_ticks = 1500000U;

    if (!fr_validate()) {
        esp_rom_printf("[P4FR] Reset refused\n");
        return;
    }

    esp_rom_printf(
        "[P4FR] Arming RWDT: action=%u ticks=%u\n",
        (unsigned int)WDT_STAGE_ACTION_RESET_SYSTEM,
        (unsigned int)timeout_ticks
    );

    esp_rom_delay_us(100000);

    wdt_hal_init(&ctx, WDT_RWDT, 0, false);
    wdt_hal_write_protect_disable(&ctx);
    wdt_hal_disable(&ctx);
    wdt_hal_set_flashboot_en(&ctx, false);

    wdt_hal_config_stage(
        &ctx, WDT_STAGE0,
        timeout_ticks,
        WDT_STAGE_ACTION_RESET_SYSTEM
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

    fr_fence();

    wdt_hal_enable(&ctx);
    wdt_hal_write_protect_enable(&ctx);

    fr_fence();

    for (;;)
        __asm__ volatile("nop");
}

static void fr_append(void)
{
    if (p4fr_attach(
            &fr_ctx,
            &flight_recorder) != P4FR_OK) {
        esp_rom_printf("[P4FR] Attach failed\n");
        return;
    }

    esp_rom_printf(
        "[P4FR] Recovered next sequence: %u\n",
        (unsigned int)fr_ctx.next_sequence
    );

    fr_record_test(fr_ctx.next_sequence);

    fr_validate();
}

static void fr_interrupt_write(void)
{
    uint32_t sequence;
    uint32_t slot;

    if (!fr_validate())
        return;

    if (p4fr_attach(
            &fr_ctx,
            &flight_recorder) != P4FR_OK) {
        esp_rom_printf("[P4FR] Attach failed\n");
        return;
    }

    sequence = fr_ctx.next_sequence;
    slot = (sequence - 1U) % P4FR_CAPACITY;

    esp_rom_printf(
        "[P4FR] Incomplete write: sequence=%u slot=%u\n",
        (unsigned int)sequence,
        (unsigned int)slot
    );

    flight_recorder.events[slot].commit = 0;

    fr_fence();

    flight_recorder.events[slot].sequence = sequence;
    flight_recorder.events[slot].event_id = P4FR_TEST;
    flight_recorder.events[slot].arg0 = 0xdeadbeefU;

    fr_fence();

    /*
     * Deliberately omit the final commit.
     */
    fr_watchdog_reset();
}

void p4_flight_recorder_test(void)
{
    uint8_t c;

    __asm__ __volatile__(
        "csrci mstatus, 8" ::: "memory");

    esp_rom_printf("\n");
    esp_rom_printf("P4Linux Flight Recorder v1\n");

    esp_rom_printf(
        "[P4FR] Base: 0x%08x\n",
        (unsigned int)(uintptr_t)&flight_recorder);

    esp_rom_printf(
        "[P4FR] Size: %u bytes\n",
        (unsigned int)sizeof(flight_recorder));

    fr_check(
        (uintptr_t)&flight_recorder == P4FR_BASE &&
        sizeof(flight_recorder) == P4FR_SIZE,
        "FR01-HW Physical layout");

    fr_dump();

    esp_rom_printf(
        "[P4FR] Commands: t=tests, d=dump, v=validate, w=RWDT, i=incomplete, a=append\n");

#if P4_CSR_PROBE_TEST
    esp_rom_printf(
        "[P4CSR] Command: c=protected CSR tests\n");
#endif

#if P4_CYCLE_TEST
    esp_rom_printf(
        "[P4CYCLE] Command: y=cycle counter tests\n");
#endif

    for (;;) {
        if (esp_rom_output_rx_one_char(&c) != 0) {
            esp_rom_delay_us(1000);
            continue;
        }

        switch (c) {
#if P4_CSR_PROBE_TEST
        case 'c':
            p4_csr_probe_run();
            break;
#endif

#if P4_CYCLE_TEST
        case 'y':
            p4_cycle_test();
            break;
#endif

        case 't':
            fr_run_tests();
            break;

        case 'd':
            fr_dump();
            break;

        case 'v':
            fr_validate();
            break;

        case 'w':
            fr_watchdog_reset();
            break;

        case 'i':
            fr_interrupt_write();
            break;

        case 'a':
            fr_append();
            break;

        default:
            break;
        }
    }
}
