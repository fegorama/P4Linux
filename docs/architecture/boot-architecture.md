# Boot architecture

## Implemented boot path

1. ESP32-P4 ROM boots from SPI flash and starts the ESP-IDF second-stage bootloader. The observed board boot sequence and image validation are recorded in the [BOOT14 evidence](../esp32p4/milestone-v0.20.0.md).
2. The second stage initializes the platform required by the P4Linux loader. P4Linux enters `start_cpu0`, masks machine interrupts and disables the inherited RTC watchdog. The loader's source defines the available diagnostic and native boot profiles. [Loader](../../bootloader/esp32p4/main/loader.c) · [Component configuration](../../bootloader/esp32p4/main/CMakeLists.txt)
3. The native Linux profile checks flash and PSRAM, validates P4IMG headers and payload CRCs, copies the kernel, initramfs and DTB from their partitions, validates the RISC-V Image and prepares the handoff. CRC protects against accidental corruption. A trust and authenticity policy remains open. [Image loader](../../bsp/esp32p4/src/p4_image.c) · [Linux image validator](../../bsp/esp32p4/src/p4_linux.c) · [Partition table](../../bootloader/esp32p4/partitions.csv)
4. With `P4_LINUX_ENTER` enabled, the assembly handoff clears MIE and MPRV, clears `mscratch`, issues memory and instruction fences, and jumps to the kernel with hart ID in `a0` and physical DTB address in `a1`. The current profile uses hart 0. [Handoff contract](../../bsp/esp32p4/include/p4_handoff.h) · [Assembly entry](../../bsp/esp32p4/src/p4_handoff_entry.S)
5. Linux installs its own trap and IRQ handling, probes timing and console devices, unpacks the initramfs and runs PID 1 where the userspace profile is installed. [Timing bring-up](../esp32p4/milestone-v0.18.0.md) · [PID 1](../esp32p4/milestone-v0.19.0.md)

## Diagnostic path and packaging

The Flight Recorder and standalone retention monitors are separate profiles from Linux boot. The recorder can enable protected CSR probes, which in turn enable the cycle-counter test. The diagnostic initramfs build uses [p4build-diagnostic.sh](../../scripts/p4build-diagnostic.sh). [p4prepare-dtb.sh](../../scripts/p4prepare-dtb.sh) currently derives initrd bounds from a QEMU Buildroot cpio path. For a physical run, pair the final DTB bounds with the exact cpio packed by [p4mkimage.py](../../scripts/p4mkimage.py). The script path alone cannot establish the payload used by a historical build.

## Validated and target scope

Versioned milestones identify the first physical Linux boot at project commit `1cf67c9`, followed by BOOT08 PID 1 and BOOT14 native UART. The release target still needs a reproducible manifest across both Git trees, configuration and payload hashes, negative image tests and a settled watchdog ownership policy. [ADR-0003](../decisions/ADR-0003-p4img-psram-handoff.md) · [ADR-0016](../decisions/ADR-0016-production-watchdog.md)
