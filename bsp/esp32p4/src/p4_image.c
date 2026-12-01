#include "p4_image.h"
#include "p4_flash.h"

#include "esp_rom_sys.h"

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

