#include "p4_image.h"
#include "p4_flash.h"

#include "esp_rom_sys.h"

#include "esp_attr.h"
#include "esp_private/esp_psram_extram.h"
#include "hal/cache_hal.h"

#define P4_PSRAM_BASE       0x48000000U
#define P4_PSRAM_END        0x4A000000U
#define P4_CACHE_LINE_SIZE  64U
#define P4_PAGE_SIZE        4096U

const p4_image_partition_t p4_image_partitions[3] = {
    {
        .flash_offset = P4_FLASH_KERNEL_OFF,
        .capacity = P4_FLASH_KERNEL_SIZE,
        .type = P4_IMAGE_KERNEL,
        .load_address = P4_KERNEL_LOAD_ADDR,
        .name = "KERNEL"
    },
    {
        .flash_offset = P4_FLASH_INITRAMFS_OFF,
        .capacity = P4_FLASH_INITRAMFS_SIZE,
        .type = P4_IMAGE_INITRAMFS,
        .load_address = P4_INITRAMFS_LOAD_ADDR,
        .name = "INITRAMFS"
    },
    {
        .flash_offset = P4_FLASH_DTB_OFF,
        .capacity = P4_FLASH_DTB_SIZE,
        .type = P4_IMAGE_DTB,
        .load_address = P4_DTB_LOAD_ADDR,
        .name = "DTB"
    }
};

static uint32_t p4_image_crc32(
    const void *buffer,
    size_t length)
{
    const uint8_t *data = buffer;
    uint32_t crc = 0xFFFFFFFFU;

    while (length--) {
        crc ^= *data++;

        for (unsigned int bit = 0; bit < 8; bit++) {
            if (crc & 1U)
                crc = (crc >> 1) ^ 0xEDB88320U;
            else
                crc >>= 1;
        }
    }

    return crc ^ 0xFFFFFFFFU;
}

static bool p4_image_error(
    const char *reason)
{
    esp_rom_printf("[P4IMG] ERROR: %s\n", reason);
    return false;
}

static bool p4_image_check_header(
    const p4_image_partition_t *partition,
    const p4_image_header_t *header)
{
    if (header->magic != P4_IMAGE_MAGIC)
        return p4_image_error("Invalid magic");

    if (header->version != P4_IMAGE_VERSION)
        return p4_image_error("Unsupported version");

    if (header->header_size != P4_IMAGE_HEADER_SIZE)
        return p4_image_error("Invalid header size");

    p4_image_header_t copy = *header;

    uint32_t expected_crc = copy.header_crc32;

    copy.header_crc32 = 0;

    uint32_t actual_crc = p4_image_crc32(
        &copy,
        sizeof(copy)
    );

    if (actual_crc != expected_crc)
        return p4_image_error("Header CRC32 mismatch");

    if (header->type != partition->type)
        return p4_image_error("Invalid image type");

    if (header->load_address != partition->load_address)
        return p4_image_error("Invalid load address");

    if (header->payload_size == 0)
        return p4_image_error("Empty payload");

    if (partition->capacity < P4_IMAGE_HEADER_SIZE)
        return p4_image_error("Invalid partition capacity");

    if (header->payload_size >
        partition->capacity - P4_IMAGE_HEADER_SIZE)
        return p4_image_error("Payload exceeds partition");

    if (header->flags != 0)
        return p4_image_error("Unsupported flags");

    for (size_t i = 0; i < 7; i++) {
        if (header->reserved[i] != 0)
            return p4_image_error("Reserved field not zero");
    }

    return true;
}

bool p4_image_read_header(
    const p4_image_partition_t *partition,
    p4_image_header_t *header)
{
    if (partition == NULL || header == NULL)
        return false;

    if (partition->flash_offset >= P4_FLASH_SIZE)
        return false;

    if (partition->capacity < P4_IMAGE_HEADER_SIZE)
        return false;

    if (partition->capacity >
        P4_FLASH_SIZE - partition->flash_offset)
        return false;

    if (!p4_flash_read(
            partition->flash_offset,
            header,
            sizeof(*header)))
        return p4_image_error("Cannot read header");

    return p4_image_check_header(
        partition,
        header
    );
}

bool p4_image_validate(
    const p4_image_partition_t *partition,
    p4_image_header_t *header)
{
    uint32_t actual_crc;

    if (partition == NULL || header == NULL)
        return false;

    esp_rom_printf(
        "\n[P4IMG] Validating %s\n",
        partition->name
    );

    if (!p4_image_read_header(partition, header))
        return false;

    esp_rom_printf(
        "[P4IMG-01] Header validation OK\n"
    );

    esp_rom_printf(
        "[P4IMG-02] Header CRC32: 0x%08x\n",
        header->header_crc32
    );

    esp_rom_printf(
        "[P4IMG] Payload size: %u bytes\n",
        header->payload_size
    );

    esp_rom_printf(
        "[P4IMG] Load address: 0x%08x\n",
        header->load_address
    );

    uint32_t payload_offset =
        partition->flash_offset +
        P4_IMAGE_HEADER_SIZE;

    if (!p4_flash_crc32(
            payload_offset,
            header->payload_size,
            &actual_crc))
        return p4_image_error("Cannot read payload");

    if (actual_crc != header->payload_crc32) {

        esp_rom_printf(
            "[P4IMG] Expected CRC32: 0x%08x\n",
            header->payload_crc32
        );

        esp_rom_printf(
            "[P4IMG] Actual CRC32:   0x%08x\n",
            actual_crc
        );

        return p4_image_error("Payload CRC32 mismatch");
    }

    esp_rom_printf(
        "[P4IMG-03] Payload CRC32: 0x%08x OK\n",
        actual_crc
    );

    esp_rom_printf(
        "[P4IMG] %s VALIDATION SUCCESS\n",
        partition->name
    );

    return true;
}

bool p4_image_test(void)
{
    p4_image_header_t header;

    for (size_t i = 0; i < 3; i++) {

        if (!p4_image_validate(
                &p4_image_partitions[i],
                &header))
            return false;
    }

    esp_rom_printf(
        "\n[P4IMG] ALL IMAGES VALIDATED\n"
    );

    return true;
}

static bool p4_image_destination_valid(
    const p4_image_header_t *header)
{
    uint32_t address = header->load_address;
    uint32_t limit;

    switch (header->type) {

    case P4_IMAGE_KERNEL:
        if (address != P4_KERNEL_LOAD_ADDR)
            return false;

        limit = P4_INITRAMFS_LOAD_ADDR;
        break;

    case P4_IMAGE_INITRAMFS:
        if (address != P4_INITRAMFS_LOAD_ADDR)
            return false;

        limit = P4_DTB_LOAD_ADDR;
        break;

    case P4_IMAGE_DTB:
        if (address != P4_DTB_LOAD_ADDR)
            return false;

        limit = P4_DTB_LOAD_ADDR + 0x10000U;
        break;

    default:
        return false;
    }

    if (address < P4_PSRAM_BASE ||
        address >= P4_PSRAM_END)
        return false;

    if (address >= limit)
        return false;

    if (header->payload_size == 0 ||
        header->payload_size > limit - address)
        return false;

    if (address & (P4_CACHE_LINE_SIZE - 1U))
        return false;

    uint32_t end = address + header->payload_size;

    for (uint32_t page = address;
         page < end;
         page += P4_PAGE_SIZE) {

        if (!esp_psram_check_ptr_addr(
                (const void *)(uintptr_t)page))
            return false;
    }

    return esp_psram_check_ptr_addr(
        (const void *)(uintptr_t)(end - 1U)
    );
}

static bool IRAM_ATTR p4_image_cache_sync(
    uint32_t address,
    uint32_t length)
{
    uint32_t aligned_size =
        (length + P4_CACHE_LINE_SIZE - 1U) &
        ~(P4_CACHE_LINE_SIZE - 1U);

    __asm__ volatile(
        "fence rw, rw" ::: "memory"
    );

    if (!cache_hal_writeback_addr(
            address, aligned_size))
        return false;

    __asm__ volatile(
        "fence rw, rw" ::: "memory"
    );

    if (!cache_hal_invalidate_addr(
            address, aligned_size))
        return false;

    __asm__ volatile(
        "fence rw, rw\n"
        "fence.i"
        ::: "memory"
    );

    return true;
}

bool p4_image_load(
    const p4_image_partition_t *partition,
    p4_image_header_t *header)
{
    if (partition == NULL || header == NULL)
        return false;

    /*
     * Validate the complete image in flash
     * before modifying external memory.
     */
    if (!p4_image_validate(partition, header))
        return false;

    if (!p4_image_destination_valid(header))
        return p4_image_error(
            "Invalid PSRAM destination"
        );

    uint32_t source =
        partition->flash_offset +
        P4_IMAGE_HEADER_SIZE;

    uint32_t destination =
        header->load_address;

    esp_rom_printf(
        "\n[LOAD] Loading %s\n",
        partition->name
    );

    esp_rom_printf(
        "[LOAD] Flash source: 0x%08x\n",
        source
    );

    esp_rom_printf(
        "[LOAD] PSRAM destination: 0x%08x\n",
        destination
    );

    esp_rom_printf(
        "[LOAD] Size: %u bytes\n",
        header->payload_size
    );

    if (!p4_flash_read(
            source,
            (void *)(uintptr_t)destination,
            header->payload_size))
        return p4_image_error(
            "Flash to PSRAM transfer failed"
        );

    esp_rom_printf(
        "[LOAD-01] Transfer complete\n"
    );

    if (!p4_image_cache_sync(
            destination,
            header->payload_size))
        return p4_image_error(
            "Cache synchronization failed"
        );

    esp_rom_printf(
        "[LOAD-02] Cache synchronization OK\n"
    );

    uint32_t actual_crc = p4_image_crc32(
        (const void *)(uintptr_t)destination,
        header->payload_size
    );

    esp_rom_printf(
        "[LOAD] Expected CRC32: 0x%08x\n",
        header->payload_crc32
    );

    esp_rom_printf(
        "[LOAD] PSRAM CRC32:    0x%08x\n",
        actual_crc
    );

    if (actual_crc != header->payload_crc32)
        return p4_image_error(
            "PSRAM CRC32 mismatch"
        );

    esp_rom_printf(
        "[LOAD-03] PSRAM integrity OK\n"
    );

    esp_rom_printf(
        "[LOAD] %s SUCCESS\n",
        partition->name
    );

    return true;
}

bool p4_image_load_all(void)
{
    p4_image_header_t header;

    for (size_t i = 0; i < 3; i++) {

        if (!p4_image_load(
                &p4_image_partitions[i],
                &header))
            return false;
    }

    esp_rom_printf(
        "\n[LOAD] ALL IMAGES LOADED\n"
    );

    return true;
}

