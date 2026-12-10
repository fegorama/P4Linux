# Memory map

Ranges in this table use an exclusive upper bound. These entries describe the current project profile and do not exhaust the SoC address space.

| Region | Address or range | Source and scope |
| --- | --- | --- |
| PSRAM | `0x48000000–0x4A000000` | 32 MiB in [DTS](../../device-tree/esp32p4/p4linux-esp32p4.dts) and BOOT08. |
| Kernel placement | `0x48000000–0x48400000` | Loader window in [p4_linux.h](../../bsp/esp32p4/include/p4_linux.h). |
| Initramfs placement | `0x48400000–0x48800000` | Project window in [DTB script](../../scripts/p4prepare-dtb.sh). Actual end comes from the chosen payload size. |
| DTB placement | `0x48800000` | Load address in [p4_image.h](../../bsp/esp32p4/include/p4_image.h). |
| Flight Recorder | `0x50108080–0x5010A080` | 8192-byte RTC no-init region in the diagnostic ELF and [ABI](../../include/p4linux/p4fr_abi.h). |
| CLIC | `0x20800000–0x20802000` | DTS MMIO resource. |
| UART0 | `0x500CA000–0x500CB000` | DTS MMIO resource and BOOT14. |
| CPU0 interrupt matrix | `0x500D6000–0x500D6800` | DTS resource and [BSP header](../../bsp/esp32p4/include/p4_clic.h). |
| SYSTIMER | `0x500E2000–0x500E3000` | DTS MMIO resource and [BSP header](../../bsp/esp32p4/include/p4_systimer.h). |

The [Phase 4 qualification](../validation/esp32p4/phase4-bsp-qualification.md)
uses mutually exclusive image profiles. The autonomous ELF reserves
PSRAM `0x48000000–0x48010000` for the diagnostic U-mode data and
`0x48010000–0x48020000` for diagnostic U-mode code. The baseline
read/write and execute test buffer is `0x48020000–0x48021000` and the
extended test variant reserves `0x48020000–0x48120000`. These test
allocations overlap the kernel placement window only across profiles.
The prepare-only image loads payloads into that window instead of
running the autonomous PSRAM tests. The ESP-IDF boot PSRAM check samples
one word per 32 bytes in its mapped regions with configured exclusions.
BSP mapping covers all 8,192 pages and the extended destructive
pattern test is confined to its own 1 MiB allocation.

SPI flash partition offsets are a distinct address space specified by the [partition table](../../bootloader/esp32p4/partitions.csv). The complete SRAM and LP RAM maps, reserved ROM ranges, DMA permissions, cache aliases and region attributes are TBD. The recorder slot establishes one verified LP RAM allocation. See [memory architecture](../architecture/memory-architecture.md) for runtime ownership.
