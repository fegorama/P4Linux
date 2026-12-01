#include "p4_flash.h"

#include "esp_attr.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_flash_internal.h"
#include "esp_rom_sys.h"
#include "esp_memory_utils.h"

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

bool p4_flash_test(void)
{
    uint8_t header[16];
    uint32_t crc1;
    uint32_t crc2;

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

    return true;
}

