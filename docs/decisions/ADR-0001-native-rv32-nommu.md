---
id: ADR-0001
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0001 — Run Linux natively on RV32 NOMMU

## Context and problem statement

The ESP32-P4 port needs a native kernel on a microcontroller without an MMU.

## Decision drivers and constraints

RV32 execution, 32 MiB PSRAM, direct peripheral access.

## Considered options

Emulation and a resident RTOS would add runtime layers. QEMU virt remains a reference platform. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use native Linux in M-mode on the ESP32-P4 with a single active core during bring-up. Keep ESP-IDF in initialization and diagnostics. Linux runs without a resident FreeRTOS scheduler.

**Approval basis** — AGENTS.md and the v0.19.0 milestone record this architecture.

## Consequences

Platform-specific drivers and memory rules are required. Single-core evidence leaves SMP behavior open.

## Validation

BOOT08 reached PID 1 and sustained native userspace on physical hardware.

**Acceptance and regression criteria** — Reproduce native boot and PID 1 on hardware and retain the independent 32 MiB QEMU baseline.

## References

- [`docs/esp32p4/milestone-v0.19.0.md`](../../docs/esp32p4/milestone-v0.19.0.md)
- [`configs/p4linux_esp32p4_defconfig`](../../configs/p4linux_esp32p4_defconfig)
- Revision evidence — P4Linux `1cf67c9`, `d2a1dbf`
