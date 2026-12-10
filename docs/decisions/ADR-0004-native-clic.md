---
id: ADR-0004
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0004 — Use native CLIC and the ESP32-P4 interrupt matrix

## Context and problem statement

Linux needs ESP32-P4 trap entry and peripheral interrupt delivery.

## Decision drivers and constraints

Preserve trap context and route hardware interrupts through the target controller.

## Considered options

The QEMU virt PLIC model remains specific to the virtual platform. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use CLIC trap entry and CPU0 interrupt-matrix routing with Linux IRQ-domain integration.

**Approval basis** — The v0.17.0 release and v0.18.0 milestone record native CLIC integration.

## Consequences

Routing and trap restoration require board-level regression tests.

## Validation

Physical early CLIC self-test passed in the v0.18.0 milestone.

**Acceptance and regression criteria** — Check CPU0 delivery, acknowledgment and trap context restoration with SYSTIMER and UART traffic.

## References

- [`bsp/esp32p4/src/p4_clic.c`](../../bsp/esp32p4/src/p4_clic.c)
- [`docs/esp32p4/milestone-v0.18.0.md`](../../docs/esp32p4/milestone-v0.18.0.md)
- Revision evidence — P4Linux `577a9c3`, `d5bbe52`, `8aa5a4f`. Kernel `dd29063e3`, `ceba5acca`.
