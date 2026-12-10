---
id: ADR-0008
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0008 — Expose UART0 through Linux serial_core

## Context and problem statement

The port needs early diagnostics and a bidirectional native console.

## Decision drivers and constraints

Use validated UART0 pin and clock setup and CPU0 interrupt routing.

## Considered options

A firmware-mediated console would add a runtime dependency. Dynamic clock and termios support would broaden the milestone. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Hand off from ESP32-P4 earlycon to the native serial_core console and TTY at `/dev/ttyP0`. Keep the validated fixed 115200 8N1 configuration and detect the inherited clock.

**Approval basis** — The v0.20.0 milestone records the driver and its supported configuration.

## Consequences

The validated scope covers UART0. Bulk RX and lifecycle validation remain open.

## Validation

BOOT14 reports 10/10 UART diagnostics and 1024/1024 matching bulk TX bytes.

**Acceptance and regression criteria** — Verify early console handoff, bidirectional I/O and byte-for-byte data integrity.

## References

- [`docs/esp32p4/milestone-v0.20.0.md`](../../docs/esp32p4/milestone-v0.20.0.md)
- [`kernel/drivers/tty/serial/esp32p4_uart.c`](../../kernel/drivers/tty/serial/esp32p4_uart.c)
- Revision evidence — P4Linux `759024a`. Kernel `35b257738`.
