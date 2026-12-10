/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * ESP32-P4 native 64-bit machine cycle counter.
 */

#include <stdint.h>
#include "esp_attr.h"
#include "p4_cycle.h"

int IRAM_ATTR p4_cycle_read64(uint64_t *value)
{
    uint32_t high1;
    uint32_t low;
    uint32_t high2;

    if (!value)
        return P4_CYCLE_ERR_ARG;

    for (unsigned int i = 0;
         i < P4_CYCLE_MAX_RETRIES;
         i++) {

        __asm__ volatile(
            "csrr %0, mcycleh\n"
            "csrr %1, mcycle\n"
            "csrr %2, mcycleh\n"
            : "=&r"(high1),
              "=&r"(low),
              "=&r"(high2)
            :
            : "memory"
        );

        if (high1 == high2) {
            *value = ((uint64_t)high2 << 32) | low;
            return P4_CYCLE_OK;
        }
    }

    return P4_CYCLE_ERR_RETRY;
}
