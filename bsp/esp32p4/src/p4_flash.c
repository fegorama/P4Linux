#include "p4_flash.h"

#include "esp_attr.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_flash_internal.h"
#include "esp_rom_sys.h"
#include "esp_memory_utils.h"

#ifdef P4_FLASH_CLOCK_TEST
#include "hal/cache_hal.h"
#include "hal/cache_ll.h"
#include "p4_mmio.h"
#include "p4_systimer.h"
#include "soc/spi_mem_reg.h"
#endif

#ifdef P4_FLASH_RWDT_TEST
#include "esp_rom_uart.h"
#include "hal/wdt_hal.h"
#include "soc/lp_clkrst_reg.h"
#include "soc/lp_wdt_reg.h"
#endif

static DRAM_ATTR uint8_t flash_buffer[P4_FLASH_BUFFER_SIZE]
    __attribute__((aligned(64)));

static bool flash_initialized;

static bool p4_flash_range_valid(
    uint32_t address,
    size_t length)
{
    if (address > P4_FLASH_SIZE)
        return false;

    if (length > P4_FLASH_SIZE - address)
        return false;

    return true;
}

bool p4_flash_init(void)
{
    esp_err_t err;

    if (flash_initialized)
        return true;

    /*
     * NOOS requires interrupts to remain disabled.
     */
    __asm__ volatile(
        "csrci mstatus, 8"
        ::: "memory"
    );

    if (esp_flash_default_chip == NULL) {

        err = esp_flash_init_default_chip();

        if (err != ESP_OK) {
            esp_rom_printf(
                "[FLASH-01] Init error: 0x%x\n",
                (unsigned int)err
            );

            return false;
        }
    }

    if (esp_flash_default_chip == NULL)
        return false;

    err = esp_flash_app_disable_os_functions(
        esp_flash_default_chip
    );

    if (err != ESP_OK)
        return false;

    if (esp_flash_default_chip->size != P4_FLASH_SIZE) {
        esp_rom_printf(
            "[FLASH-01] Unexpected size: %u\n",
            (unsigned int)esp_flash_default_chip->size
        );

        return false;
    }

    if (!esp_ptr_in_dram(flash_buffer) ||
        !esp_ptr_in_dram(
            flash_buffer + sizeof(flash_buffer) - 1U))
        return false;

    flash_initialized = true;

    esp_rom_printf(
        "[FLASH-01] NOOS initialization OK\n"
    );

    esp_rom_printf(
        "[FLASH-01] Flash size: %u bytes\n",
        (unsigned int)esp_flash_default_chip->size
    );

    esp_rom_printf(
        "[FLASH-02] Internal buffer: 0x%08x\n",
        (unsigned int)(uintptr_t)flash_buffer
    );

    return true;
}

bool p4_flash_read(
    uint32_t address,
    void *destination,
    size_t length)
{
    uint8_t *dst = destination;

    if (!flash_initialized)
        return false;

    if (!p4_flash_range_valid(address, length))
        return false;

    if (length == 0)
        return true;

    if (destination == NULL)
        return false;

    while (length != 0) {

        size_t chunk = length;

        if (chunk > sizeof(flash_buffer))
            chunk = sizeof(flash_buffer);

        esp_err_t err = esp_flash_read(
            esp_flash_default_chip,
            flash_buffer,
            address,
            (uint32_t)chunk
        );

        if (err != ESP_OK) {
            esp_rom_printf(
                "[FLASH] Read error at 0x%08x: 0x%x\n",
                address,
                (unsigned int)err
            );

            return false;
        }

        /*
         * External memory cache has been restored
         * before esp_flash_read() returns.
         */
        for (size_t i = 0; i < chunk; i++)
            dst[i] = flash_buffer[i];

        address += (uint32_t)chunk;
        dst += chunk;
        length -= chunk;
    }

    return true;
}

static uint32_t crc32_update(
    uint32_t crc,
    const uint8_t *data,
    size_t length)
{
    while (length--) {

        crc ^= *data++;

        for (unsigned int bit = 0; bit < 8; bit++) {

            if (crc & 1U)
                crc = (crc >> 1) ^ 0xEDB88320U;
            else
                crc >>= 1;
        }
    }

    return crc;
}

bool p4_flash_crc32(
    uint32_t address,
    size_t length,
    uint32_t *result)
{
    uint32_t crc = 0xFFFFFFFFU;

    if (!flash_initialized || result == NULL)
        return false;

    if (!p4_flash_range_valid(address, length))
        return false;

    while (length != 0) {

        size_t chunk = length;

        if (chunk > sizeof(flash_buffer))
            chunk = sizeof(flash_buffer);

        esp_err_t err = esp_flash_read(
            esp_flash_default_chip,
            flash_buffer,
            address,
            (uint32_t)chunk
        );

        if (err != ESP_OK)
            return false;

        crc = crc32_update(
            crc,
            flash_buffer,
            chunk
        );

        address += (uint32_t)chunk;
        length -= chunk;
    }

    *result = crc ^ 0xFFFFFFFFU;

    return true;
}

#ifdef P4_FLASH_CLOCK_TEST
static bool IRAM_ATTR flash_clock_snapshot(uint32_t *value)
{
    p4_mmio_write32(P4_SYSTIMER_UNIT0_OP, P4_SYSTIMER_UPDATE);
    p4_mmio_fence();

    for (uint32_t poll = 0; poll < P4_SYSTIMER_TIMEOUT; poll++) {
        if (p4_mmio_read32(P4_SYSTIMER_UNIT0_OP) & P4_SYSTIMER_VALID) {
            *value = p4_mmio_read32(P4_SYSTIMER_VALUE_LO);
            return true;
        }
    }

    return false;
}

static bool IRAM_ATTR flash_clock_cache_test(
    const esp_flash_os_functions_t *guard,
    void *arg,
    uint32_t *delta)
{
    uint32_t first;
    uint32_t last;
    bool advanced = false;

    if (p4_mmio_read32(SPI1_MEM_C_CMD_REG) != 0 ||
        guard->start(arg) != ESP_OK)
        return false;

    /* No command is issued while the guard owns the cache. */
    if (!cache_hal_is_cache_enabled(CACHE_LL_LEVEL_EXT_MEM,
                                    CACHE_TYPE_INSTRUCTION) &&
        !cache_hal_is_cache_enabled(CACHE_LL_LEVEL_EXT_MEM,
                                    CACHE_TYPE_DATA) &&
        flash_clock_snapshot(&first) && flash_clock_snapshot(&last)) {
        *delta = last - first;
        advanced = *delta != 0 && *delta < P4_SYSTIMER_FREQ;
    }

    return guard->end(arg) == ESP_OK && advanced;
}
#endif

#ifdef P4_FLASH_RWDT_TEST
static bool IRAM_ATTR flash_rwdt_wait(
    const esp_flash_os_functions_t *guard,
    void *arg,
    wdt_hal_context_t *wdt)
{
    if (p4_mmio_read32(SPI1_MEM_C_CMD_REG) != 0 ||
        guard->start(arg) != ESP_OK)
        return false;

    wdt_hal_write_protect_disable(wdt);
    wdt_hal_enable(wdt);
    wdt_hal_write_protect_enable(wdt);
    p4_mmio_fence();

    /* Intentional software stall. The armed LP watchdog reboots CPU0. */
    for (;;)
        __asm__ volatile ("nop");
}

static bool flash_rwdt_test(void)
{
    const uint32_t timeout_ticks = 1500000U;
    const uint32_t stage_mask =
        LP_WDT_WDT_STG0_M | LP_WDT_WDT_STG1_M | LP_WDT_WDT_STG2_M |
        LP_WDT_WDT_STG3_M | LP_WDT_WDT_FLASHBOOT_MOD_EN_M | LP_WDT_WDT_EN_M;
    wdt_hal_context_t wdt;
    uint8_t command;

    esp_rom_printf("[FLASH-RWDT] Disarmed. Send r within 15 s to reset\n");
    for (uint32_t slot = 0; slot < 15000U; slot++) {
        if (esp_rom_output_rx_one_char(&command) == 0 && command == 'r') {
            uint32_t config;
            uint32_t hold;
            uint32_t clock;
            esp_flash_t *chip = esp_flash_default_chip;

            wdt_hal_init(&wdt, WDT_RWDT, 0, false);
            wdt_hal_write_protect_disable(&wdt);
            wdt_hal_disable(&wdt);
            wdt_hal_set_flashboot_en(&wdt, false);
            wdt_hal_config_stage(&wdt, WDT_STAGE0, timeout_ticks,
                                 WDT_STAGE_ACTION_RESET_SYSTEM);
            wdt_hal_config_stage(&wdt, WDT_STAGE1, 0, WDT_STAGE_ACTION_OFF);
            wdt_hal_config_stage(&wdt, WDT_STAGE2, 0, WDT_STAGE_ACTION_OFF);
            wdt_hal_config_stage(&wdt, WDT_STAGE3, 0, WDT_STAGE_ACTION_OFF);
            wdt_hal_write_protect_enable(&wdt);
            p4_mmio_fence();

            config = p4_mmio_read32(LP_WDT_CONFIG0_REG);
            hold = p4_mmio_read32(LP_WDT_CONFIG1_REG);
            clock = p4_mmio_read32(LP_CLKRST_LP_CLK_CONF_REG) &
                    LP_CLKRST_SLOW_CLK_SEL_M;
            if ((config & stage_mask) !=
                ((uint32_t)WDT_STAGE_ACTION_RESET_SYSTEM << LP_WDT_WDT_STG0_S) ||
                hold == 0)
                return false;

            esp_rom_printf("[FLASH-RWDT] Arming: request=%u hold=%u slow_sel=%u\n",
                           (unsigned int)timeout_ticks, (unsigned int)hold,
                           (unsigned int)(clock >> LP_CLKRST_SLOW_CLK_SEL_S));
            return flash_rwdt_wait(chip->os_func, chip->os_func_data, &wdt);
        }
        esp_rom_delay_us(1000);
    }

    return true;
}
#endif

bool p4_flash_test(void)
{
    uint8_t header[16];
    uint32_t crc1;
    uint32_t crc2;

#ifdef P4_FLASH_CLOCK_TEST
    uint32_t delta = 0;
    esp_flash_t *chip = esp_flash_default_chip;
    bool clock_ok;

    if (!flash_initialized)
        return false;

    p4_systimer_init();
    clock_ok = flash_clock_cache_test(chip->os_func, chip->os_func_data, &delta);
    esp_rom_printf("[FLASH-CLOCK] Cache guard: %s, delta=%u ticks\n",
                   clock_ok ? "PASS" : "FAIL", (unsigned int)delta);
    if (!clock_ok)
        return false;
#endif

    static const uint8_t crc_vector[] = "123456789";

    uint32_t known_crc = crc32_update(
        0xFFFFFFFFU,
        crc_vector,
        sizeof(crc_vector) - 1U
    ) ^ 0xFFFFFFFFU;

    if (known_crc != 0xCBF43926U)
        return false;

    esp_rom_printf(
        "[FLASH-03] CRC32 reference vector OK\n"
    );

    if (!p4_flash_read(
            P4_FLASH_FACTORY_OFF,
            header,
            sizeof(header)))
        return false;

    if (header[0] != 0xE9U) {
        esp_rom_printf(
            "[FLASH-04] Invalid ESP image magic: 0x%02x\n",
            header[0]
        );

        return false;
    }

    esp_rom_printf(
        "[FLASH-04] Factory image magic OK: 0x%02x\n",
        header[0]
    );

    if (!p4_flash_crc32(
            P4_FLASH_FACTORY_OFF,
            P4_FLASH_BUFFER_SIZE,
            &crc1))
        return false;

    if (!p4_flash_crc32(
            P4_FLASH_FACTORY_OFF,
            P4_FLASH_BUFFER_SIZE,
            &crc2))
        return false;

    if (crc1 != crc2)
        return false;

    esp_rom_printf(
        "[FLASH-05] Factory CRC32: 0x%08x\n",
        crc1
    );

    esp_rom_printf(
        "[FLASH-05] Repeated read OK\n"
    );

    if (p4_flash_read(
            P4_FLASH_SIZE - 4U,
            header,
            8U))
        return false;

    if (p4_flash_read(
            0xFFFFFFFFU,
            header,
            1U))
        return false;

    esp_rom_printf(
        "[FLASH-06] Bounds checking OK\n"
    );

    esp_rom_printf("[FLASH] SUCCESS\n");

#ifdef P4_FLASH_RWDT_TEST
    return flash_rwdt_test();
#else
    return true;
#endif
}

