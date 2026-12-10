# System overview

P4Linux runs Linux 6.18 directly on the ESP32-P4. The implemented profile uses RV32 NOMMU on one active core, with the kernel in M-mode and native applications in U-mode. ESP-IDF supplies bootstrap and diagnostic infrastructure. The Linux runtime owns its scheduler, traps, interrupts and timer services. See [ADR-0001](../decisions/ADR-0001-native-rv32-nommu.md) and [ADR-0002](../decisions/ADR-0002-linux-6-18-baseline.md).

```text
U-mode     Diagnostic /init and native BFLT applications
           Linux system-call and exception boundary
M-mode     Linux 6.18 NOMMU, RISC-V platform code and native drivers
           ESP32-P4 CLIC, SYSTIMER, UART0 and physical memory
Before     ROM, ESP-IDF second-stage loader and P4Linux startup
Linux      Diagnostics monitor OR native image validation and handoff
```

| Boundary | Implemented | Validated scope | Target or open work |
| --- | --- | --- | --- |
| BSP | Flash read and image validation, handoff, traps, CLIC, SYSTIMER and PMP exercises in [the BSP](../../bsp/esp32p4). Diagnostic builds add retention, Flight Recorder, CSR probes and cycle reads. | Standalone tests and native boot are recorded in the [physical evidence index](../validation/esp32p4/README.md). | Consolidate timer, reset and retention diagnostics before extending their runtime scope. |
| Kernel | ESP32-P4 platform configuration, native traps and an IRQ domain, SYSTIMER and UART platform drivers. | Native boot, early IRQ delivery, Linux clock registration and UART0 on physical hardware. | Production isolation, additional peripherals and broader timing and stability validation. |
| Userspace | Native diagnostic initramfs with BFLT/uClibc-ng and M-mode to U-mode transitions. | BOOT08 diagnostic PID 1 and BOOT14 serial diagnostics. | Production ABI, libc and BusyBox delivery profile remain under [ADR-0015](../decisions/ADR-0015-production-userspace.md). |
| QEMU | Separate RV32 virt configuration using its own interrupt, timer and serial devices. | 32 MiB regression and earlier 128 MiB boot. | Keep an independent reference target. Use [the QEMU evidence](../validation/qemu/README.md) for its scope. |

The standalone BSP saves trap context in its assembly entry path, uses `mscratch` in privilege-aware trap handling, and dispatches CLIC interrupts in M-mode. Linux installs its own trap entry and interrupt routing after handoff. The ESP32-P4 device tree provides the Linux-facing controller description and device IRQ assignments. [BSP trap entry](../../bsp/esp32p4/src/p4_trap_entry.S) · [Device tree](../../device-tree/esp32p4/p4linux-esp32p4.dts) · [Interrupt controller](../hardware/interrupt-controller.md)

U-mode execution enforces privilege-mode separation. The bootstrap PMP mapping permits broad PSRAM access, so the current Linux profile lacks effective kernel/userspace memory isolation. [Memory architecture](memory-architecture.md)
