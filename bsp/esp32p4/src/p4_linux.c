#include "p4_linux.h"
#include "p4_image.h"
#include "esp_rom_sys.h"

static bool p4_linux_error(const char *message)
{
    esp_rom_printf("[LINUX] ERROR: %s\n", message);
    return false;
}

bool p4_linux_validate(void)
{
    p4_image_header_t image;

    if (!p4_image_read_header(
            &p4_image_partitions[0], &image))
        return p4_linux_error("Invalid P4IMG header");

    if (image.type != P4_IMAGE_KERNEL)
        return p4_linux_error("Invalid image type");

    if (image.load_address != P4_LINUX_RAM_BASE)
        return p4_linux_error("Invalid load address");

    if (image.payload_size < P4_LINUX_HEADER_SIZE ||
        image.payload_size > P4_LINUX_KERNEL_SIZE)
        return p4_linux_error("Invalid payload size");

    const p4_linux_header_t *header =
        (const p4_linux_header_t *)
        (uintptr_t)image.load_address;

    esp_rom_printf(
        "\n[LINUX] Validating native RISC-V image\n"
    );

    if (header->magic != P4_LINUX_MAGIC)
        return p4_linux_error("Invalid RISCV magic");

    if (header->magic2 != P4_LINUX_MAGIC2)
        return p4_linux_error("Invalid RISCV magic2");

    esp_rom_printf("[LINUX-01] RISC-V magic OK\n");

    if (header->version != P4_LINUX_HEADER_VERSION)
        return p4_linux_error("Unsupported header version");

    esp_rom_printf(
        "[LINUX-02] Header version: %u.%u\n",
        header->version >> 16,
        header->version & 0xffffU
    );

    if (header->flags != 0)
        return p4_linux_error("Unsupported image flags");

    esp_rom_printf(
        "[LINUX-03] Little-endian image OK\n"
    );

    if (header->text_offset != 0)
        return p4_linux_error("Invalid M-mode text offset");

    esp_rom_printf(
        "[LINUX-04] M-mode text offset OK\n"
    );

    if (header->image_size < P4_LINUX_HEADER_SIZE ||
        header->image_size > P4_LINUX_KERNEL_SIZE)
        return p4_linux_error("Invalid kernel footprint");

    if (header->res1 != 0 ||
        header->res2 != 0 ||
        header->res3 != 0)
        return p4_linux_error("Invalid reserved fields");

    uint32_t footprint = (uint32_t)header->image_size;

    uint32_t required = footprint > image.payload_size
        ? footprint
        : image.payload_size;

    if (required >
        P4_INITRAMFS_LOAD_ADDR - image.load_address)
        return p4_linux_error("Kernel overlaps initramfs");

    esp_rom_printf(
        "[LINUX-05] Payload size: %u bytes\n",
        image.payload_size
    );

    esp_rom_printf(
        "[LINUX-05] Kernel footprint: %u bytes\n",
        footprint
    );

    esp_rom_printf(
        "[LINUX-05] Required region: %u bytes\n",
        required
    );

    esp_rom_printf(
        "[LINUX-06] Entry address: 0x%08x\n",
        image.load_address
    );

    esp_rom_printf(
        "[LINUX-06] Region end: 0x%08x\n",
        image.load_address + required
    );

    esp_rom_printf(
        "[LINUX-07] Memory layout OK\n"
    );

    esp_rom_printf(
        "[LINUX] NATIVE IMAGE VALIDATION SUCCESS\n"
    );

    return true;
}

