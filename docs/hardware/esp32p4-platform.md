# ESP32-P4 platform

The project targets a Waveshare ESP32-P4-Module-DEV-KIT. The project identifies 16 MiB SPI flash and 32 MiB PSRAM. The v0.19.0 run records silicon v1.3, PSRAM at 80 MHz and one active core. Its RV32IMAC profile is also described in the project DTS, which declares Zicsr and Zifencei for CPU0. These are configuration and tested-profile statements. Cross-revision compatibility and full ISA conformance remain UNVERIFIED. [Project board profile](../../README.md) · [Milestone](../esp32p4/milestone-v0.19.0.md) · [Device tree](../../device-tree/esp32p4/p4linux-esp32p4.dts)

The native console profile uses UART0, 115200 baud and 8N1 with a 40 MHz XTAL source on the BOOT14 setup. The Linux driver detects the clock inherited from boot. Only UART0 is covered by the release tests. The BSP diagnostics use ESP-IDF 5.5.1 in the archived configuration. [UART milestone](../esp32p4/milestone-v0.20.0.md) · [Physical test evidence](../validation/esp32p4/README.md)

Peripheral capabilities outside the implemented paths, including SD/MMC, Ethernet, DMA and SMP operation, require device-specific evidence before a support claim.
