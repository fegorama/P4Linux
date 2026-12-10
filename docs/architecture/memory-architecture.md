# Memory architecture

## Implemented layout and execution model

The loader places Linux Image, initramfs and DTB in the PSRAM windows listed in the [hardware memory map](../hardware/memory-map.md). The DTB describes 32 MiB of physical memory. The loader's placement windows describe its boot contract. The kernel's reservations and runtime ownership depend on the exact DTB and payloads.

Linux NOMMU uses physical memory without page-table translation or MMU-enforced per-process address spaces. The diagnostic profile uses BFLT and uClibc-ng. U-mode access is subject to PMP configuration. Internal SRAM supports bootstrap and low-level code, including the IRAM handoff. LP RAM holds the recorder in the diagnostic build. Cacheability and executable permissions need to be established for each region and build. [Handoff source](../../bsp/esp32p4/src/p4_handoff_entry.S) · [Recorder ABI](../../include/p4linux/p4fr_abi.h)

## Validation and open boundaries

- BOOT08 validates native PID 1, signal return and the provisional cache synchronization path with the bootstrap PSRAM RWX mapping. That mapping lacks effective kernel/userspace isolation. The standalone BSP uses different test permissions for code and data. Its access-fault results apply to the standalone test layout. [BOOT08](../esp32p4/milestone-v0.19.0.md) · [Standalone PMP](../../bsp/esp32p4/src/p4_pmp.c)
- The recorder's LP RAM reservation is confirmed for the archived diagnostic ELF and serial runs. A Linux runtime reservation or production writer is TBD. [Recorder design](../decisions/ADR-0009-flight-recorder-abi.md)
- The production PMP layout, linker reservations, cache and DMA visibility rules, PSRAM atomic guarantees and cross-core coherence requirements remain open. The final layout needs region bounds, permissions, executable and cache attributes and fault-based tests. [Production PMP](../decisions/ADR-0014-production-pmp.md) · [SMP prerequisites](../decisions/ADR-0017-multicore-support.md)
