# P4Linux v0.20.0 — Native UART

Date: 2026-12-03
Linux baseline: v6.18
Target: ESP32-P4
Status: Validated on physical hardware

## Overview

This milestone introduces a native ESP32-P4 UART0 driver
integrated with the Linux serial_core subsystem.

P4Linux now supports a native Linux serial console and
bidirectional POSIX serial communication without CPU
emulation or a resident FreeRTOS scheduler.

## Hardware configuration

| Parameter | Value |
|---|---|
| Architecture | RISC-V RV32 |
| Execution mode | M-mode kernel / U-mode userspace |
| MMU | Disabled |
| Active CPU cores | 1 |
| PSRAM | 32 MiB |
| UART peripheral | UART0 |
| MMIO base | 0x500CA000 |
| FIFO capacity | 128 bytes |
| Interrupt matrix source | 31 |
| CLIC hardware interrupt | 28 |
| Clock source | XTAL |
| Source frequency | 40000000 Hz |
| Clock predivider | 1 |
| UART integer divisor | 347 |
| UART fractional divisor | 3/16 |
| Nominal baudrate | 115200 |
| Calculated baudrate | Approximately 115212 |
| Serial format | 8N1 |
| Linux device | /dev/ttyP0 |

## Driver architecture

The native UART implementation consists of:

- drivers/tty/serial/esp32p4_uart.c
- drivers/tty/serial/esp32p4_uart.h

The driver provides:

- Linux serial_core integration.
- Native UART platform driver registration.
- Memory-mapped peripheral access.
- Interrupt-driven transmission and reception.
- TX and RX FIFO management.
- Receive timeout interrupt handling.
- UART clock detection.
- Fixed serial configuration.
- Native Linux console support.
- Early console handoff.
- POSIX terminal device access.
- Interrupt matrix routing and restoration.

## Clock management

The driver detects the UART clock configuration inherited
from the bootloader without reprogramming the hardware.

XTAL and PLL_F80M clock sources are supported with integer
clock predivision.

Unsupported clock sources and fractional predividers are
rejected explicitly.

On the validated hardware, port->uartclk is initialized
to 40000000 Hz.

## Console handoff

The early console uses:

    earlycon=esp32p4uart,mmio,0x500ca000

The native console uses:

    console=ttyP0,115200n8

The early console is disabled after successful registration
of the native console.

## Physical hardware validation

Release candidate: BOOT14

The release kernel was rebuilt in an independent build
directory using the official ESP32-P4 defconfig.

The resulting configuration matched the previously
validated development configuration.

| Test | Result |
|---|---|
| Kernel image validation | PASS |
| Initramfs validation | PASS |
| Device tree validation | PASS |
| Native Linux handoff | PASS |
| PMP initialization | PASS |
| CLIC initialization | PASS |
| SYSTIMER initialization | PASS |
| UART clock detection | PASS |
| Native console registration | PASS |
| Early console handoff | PASS |
| Userspace diagnostics | 8/8 PASS |
| UART diagnostics | 10/10 PASS |
| Bulk TX integrity | 1024/1024 bytes |
| Consecutive heartbeats | 22 |
| Observed kernel uptime | 114.48 seconds |

No kernel panic, unexpected exception or reboot was
observed during the recorded validation interval.

The transmitted 1024-byte test pattern was compared
byte-for-byte against the captured serial output.

All bytes matched the expected pattern.

## Kernel image

| Parameter | Value |
|---|---|
| Image payload size | 2777312 bytes |
| Load address | 0x48000000 |
| Payload CRC32 | 0x775841AF |
| Header CRC32 | 0xDC93C5A3 |

## QEMU regression

The existing QEMU RV32 NOMMU platform remains functional.

Validation included:

- 32 MiB RAM configuration.
- CLINT timer.
- PLIC interrupt controller.
- 8250/16550 serial console.
- BusyBox initialization and interactive login.
- POSIX file operations.
- Native BFLT application execution.
- Dynamic memory allocation.
- Timer and sleep operations.
- Successful p4hello execution with exit status 0.

No ESP32-P4-specific driver symbols were present in the
QEMU kernel.

The QEMU regression used an incremental kernel build.

## Known limitations

- UART0 only.
- Fixed 115200 baud, 8N1 configuration.
- Bootloader-dependent pin and initial clock configuration.
- No dynamic baudrate reconfiguration.
- No hardware flow control.
- No Common Clock Framework integration.
- No RTC clock source support.
- No fractional clock predivider support.
- Extended bulk RX integrity testing remains pending.
- Per-character UART error attribution remains incomplete.
- Independent shutdown/startup lifecycle testing is pending.
- Error-path fault injection has not been performed.
- One unexplained UTF-8 replacement character is observed
  immediately before the first userspace diagnostic message.
- The original byte responsible for that character has not
  been identified.
- PMP bootstrap configuration does not provide effective
  kernel/userspace memory isolation.
- Long-duration stability testing remains pending.
- Kernel coding-style observations remain outstanding.

## Next milestone

v0.21.0 — Native BusyBox userspace and interactive shell.

The next development phase will integrate the existing
NOMMU BusyBox environment with the native ESP32-P4
serial console.
