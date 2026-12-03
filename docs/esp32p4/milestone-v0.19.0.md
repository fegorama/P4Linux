# P4Linux v0.19.0 — Native Userspace

## Date

2026-12-03

## Hardware

- SoC: Espressif ESP32-P4
- Silicon revision: v1.3
- Architecture: RISC-V RV32IMAC
- CPU configuration: single core
- PSRAM: 32 MiB at 80 MHz
- SPI flash: 16 MiB

## Software

- Linux kernel: 6.18.0-p4linux
- Memory management: NOMMU
- Kernel privilege level: M-mode
- Userspace privilege level: U-mode
- Loader: P4Linux v0.12.0
- Userspace binary format: BFLT
- C library: uClibc-ng

## Implemented features

- Native ESP32-P4 PMP initialization.
- Bootstrap PSRAM RWX mapping for userspace.
- Native instruction cache synchronization.
- L1 and L2 data cache writeback.
- L1 and L2 cache invalidation.
- Signal trampoline instruction synchronization.
- Standalone diagnostic userspace.
- Diagnostic initramfs build script.

## Physical hardware validation — BOOT08

| Test | Result |
|---|---|
| USER-01 PID 1 | PASS |
| USER-02 System calls | PASS |
| USER-03 Dynamic memory (256 KiB) | PASS |
| USER-04 File operations | PASS |
| USER-05 Process creation (vfork) | PASS |
| USER-06 Signal delivery | PASS |
| USER-07 Signal return | PASS |
| USER-08 Timer and sleep | PASS |
| USER-09 Continuous execution | PASS |

Functional tests: 8 passed, 0 failed.

Continuous execution:
- 36 consecutive heartbeats.
- Last recorded kernel timestamp: 181.520866 seconds.
- No exceptions or kernel panic observed.

## Timing

- Kernel execution of /init: 295.595 ms.
- First userspace message: 319.918 ms.
- One-second nanosleep measurement: 1001 ms.
- Mean heartbeat interval: approximately 5004 ms.
- SYSTIMER frequency: 16 MHz.
- Kernel tick frequency: 250 Hz.

Timing measurements are based on the native kernel clock,
not an independent external timing reference.

## Validated image payloads

| Image | Size (bytes) | CRC32 |
|---|---:|---|
| Kernel | 2777088 | 0x539fb735 |
| Initramfs | 81408 | 0xef4cd2ff |
| DTB | 1680 | 0x8d79efd2 |

## Kernel cumulative patch

Base: Linux v6.18

SHA256:
f09cbc4e866f351d4d12df0c7ecf85b70cd50d18e1755a5253ed68a1dfb2790f

Reverse application check: PASS.

## QEMU regression

- RV32 virt machine.
- 32 MiB RAM.
- BusyBox interactive shell: PASS.
- Native application p4hello: PASS.
- Diagnostic userspace: 8 passed, 0 failed.
- Continuous execution: PASS.

## Architectural milestone

P4Linux executes a native Linux kernel and native C
userspace applications on physical ESP32-P4 hardware.

No CPU emulation or resident FreeRTOS scheduler is used
during Linux execution.

## Known limitations

- Bootstrap PMP configuration does not provide isolation.
- PSRAM is mapped RWX for userspace.
- Cache synchronization implementation is provisional.
- Single-core operation only.
- No native interactive UART TTY driver.
- No SD/MMC storage support.
- No Ethernet support.
- Long-duration and stress testing remain pending.
- Diagnostic DTB disables /dev/kmsg rate limiting.

## Next milestone

Native ESP32-P4 UART serial driver and interactive
BusyBox console.
