---
id: ADR-0003
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0003 — Load P4IMG payloads into PSRAM and hand off to Linux

## Context and problem statement

Native boot needs a flash image contract and a known entry context.

## Decision drivers and constraints

Validate size, bounds, alignment, memory overlap and payload integrity before transfer.

## Considered options

Directly jumping to a raw flash payload would require an equivalent placement and validation contract. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use the native flash reader and P4IMG metadata to validate and place Linux, DTB and initramfs payloads, then enter Linux through the native handoff.

**Approval basis** — Release history records adoption of P4IMG, PSRAM loading and the handoff.

## Consequences

CRC detects accidental corruption. A verified-boot trust model requires a separate decision.

## Validation

BOOT14 reports validation of kernel, initramfs, DTB and handoff on hardware.

**Acceptance and regression criteria** — Verify malformed payload rejection and successful Linux entry using the configured PSRAM layout.

## References

- [`bsp/esp32p4/src/p4_image.c`](../../bsp/esp32p4/src/p4_image.c)
- [`bsp/esp32p4/src/p4_handoff.c`](../../bsp/esp32p4/src/p4_handoff.c)
- [`bsp/esp32p4/src/p4_flash.c`](../../bsp/esp32p4/src/p4_flash.c)
- [`device-tree/esp32p4/p4linux-esp32p4.dts`](../../device-tree/esp32p4/p4linux-esp32p4.dts)
- [`docs/esp32p4/milestone-v0.20.0.md`](../../docs/esp32p4/milestone-v0.20.0.md)
- Revision evidence — P4Linux `3675216`, `82899ed`, `c3b9113`, `f3796d7`, `1cf67c9`.
