/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * P4Linux native cycle counter hardware tests.
 */

#include <stdint.h>
#include "esp_rom_sys.h"
#include "p4_cycle.h"

#define P4_CYCLE_TEST_ITERATIONS 100000U
#define P4_CYCLE_WRAP_POLLS      20000U

static void print_u64(const char *name, uint64_t value)
{
    esp_rom_printf(
        "[P4CYCLE] %s: 0x%08x%08x\n",
        name,
        (unsigned int)(value >> 32),
        (unsigned int)value
    );
}

void p4_cycle_test(void)
{
    uint64_t start;
    uint64_t end;
    uint64_t previous;
    uint64_t current;
    uint64_t elapsed;

    uint32_t errors = 0;
    uint32_t regressions = 0;
    uint32_t equal = 0;
    uint32_t wraps = 0;

    esp_rom_printf(
        "\n[P4CYCLE] Native cycle counter tests\n");

    if (p4_cycle_read64(&start) != P4_CYCLE_OK) {
        esp_rom_printf("[P4CYCLE] CYCLE01: FAIL\n");
        return;
    }

    print_u64("Initial counter", start);

    esp_rom_printf("[P4CYCLE] CYCLE01: PASS\n");

    if (p4_cycle_read64(0) != P4_CYCLE_ERR_ARG) {
        esp_rom_printf("[P4CYCLE] CYCLE02: FAIL\n");
        return;
    }

    esp_rom_printf("[P4CYCLE] CYCLE02: PASS\n");

    /*
     * Sustained reads and monotonicity.
     */

    if (p4_cycle_read64(&start) != P4_CYCLE_OK)
        return;

    previous = start;

    for (uint32_t i = 0;
         i < P4_CYCLE_TEST_ITERATIONS;
         i++) {

        if (p4_cycle_read64(&current) != P4_CYCLE_OK) {
            errors++;
            continue;
        }

        if (current < previous)
            regressions++;

        if (current == previous)
            equal++;

        if ((uint32_t)current < (uint32_t)previous &&
            current > previous)
            wraps++;

        previous = current;
    }

    if (p4_cycle_read64(&end) != P4_CYCLE_OK)
        return;

    elapsed = end - start;

    esp_rom_printf(
        "[P4CYCLE] Reads=%u Errors=%u\n",
        P4_CYCLE_TEST_ITERATIONS,
        errors);

    esp_rom_printf(
        "[P4CYCLE] Regressions=%u Equal=%u Wraps=%u\n",
        regressions, equal, wraps);

    print_u64("Stress elapsed cycles", elapsed);

    esp_rom_printf(
        "[P4CYCLE] CYCLE03: %s\n",
        errors == 0 ? "PASS" : "FAIL");

    esp_rom_printf(
        "[P4CYCLE] CYCLE04: %s\n",
        regressions == 0 && end > start
            ? "PASS" : "FAIL");

    /*
     * Frequency estimation.
     */

    if (p4_cycle_read64(&start) != P4_CYCLE_OK)
        return;

    esp_rom_delay_us(1000000);

    if (p4_cycle_read64(&end) != P4_CYCLE_OK)
        return;

    elapsed = end - start;

    print_u64("Cycles during nominal 1s", elapsed);

    esp_rom_printf(
        "[P4CYCLE] CYCLE05: %s\n",
        end > start ? "MEASURED" : "FAIL");

    /*
     * Natural low-word rollover.
     * Bounded polling: nominal maximum 20 seconds.
     */

    if (p4_cycle_read64(&previous) != P4_CYCLE_OK)
        return;

    wraps = 0;
    errors = 0;
    regressions = 0;

    esp_rom_printf(
        "[P4CYCLE] Waiting for natural rollover\n");

    for (uint32_t i = 0;
         i < P4_CYCLE_WRAP_POLLS;
         i++) {

        esp_rom_delay_us(1000);

        if (p4_cycle_read64(&current) != P4_CYCLE_OK) {
            errors++;
            continue;
        }

        if (current < previous) {
            regressions++;
            break;
        }

        if ((uint32_t)current < (uint32_t)previous) {

            print_u64("Before rollover", previous);
            print_u64("After rollover", current);

            if ((current >> 32) ==
                (previous >> 32) + 1U)
                wraps++;

            break;
        }

        previous = current;
    }

    esp_rom_printf(
        "[P4CYCLE] CYCLE06: %s\n",
        wraps == 1 && errors == 0 && regressions == 0
            ? "PASS" : "FAIL");

    /*
     * Read throughput benchmark.
     */

    if (p4_cycle_read64(&start) != P4_CYCLE_OK)
        return;

    errors = 0;

    for (uint32_t i = 0;
         i < P4_CYCLE_TEST_ITERATIONS;
         i++) {

        if (p4_cycle_read64(&current) != P4_CYCLE_OK)
            errors++;
    }

    if (p4_cycle_read64(&end) != P4_CYCLE_OK)
        return;

    elapsed = end - start;

    print_u64("Benchmark total cycles", elapsed);

    esp_rom_printf(
        "[P4CYCLE] Benchmark reads=%u errors=%u\n",
        P4_CYCLE_TEST_ITERATIONS,
        errors);

    esp_rom_printf(
        "[P4CYCLE] CYCLE07: %s\n",
        errors == 0 && end > start
            ? "MEASURED" : "FAIL");

    esp_rom_printf(
        "[P4CYCLE] Hardware test sequence completed\n");
}
