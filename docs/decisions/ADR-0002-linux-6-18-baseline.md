---
id: ADR-0002
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0002 — Use Linux 6.18 with distinct hardware and QEMU configurations

## Context and problem statement

The architecture baseline and ESP32-P4 port require reproducible kernel configurations.

## Decision drivers and constraints

Keep virt peripheral and ISA assumptions out of the hardware target.

## Considered options

A shared runtime configuration would couple hardware-specific settings. A newer kernel baseline requires its own evaluation. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use Linux v6.18 as the port baseline. Keep ESP32-P4 and RV32 virt configurations distinct.

**Approval basis** — The v0.18.0 and v0.20.0 milestones identify the baseline and both environments.

## Consequences

Changes to either defconfig require regression checks on both targets when they affect common behavior.

## Validation

`00b04dc` records QEMU boot. BOOT14 used the ESP32-P4 defconfig and reports a 32 MiB QEMU regression.

**Acceptance and regression criteria** — Build both configurations and verify the target drivers and ISA assumptions for each.

## References

- [`configs/p4linux_esp32p4_defconfig`](../../configs/p4linux_esp32p4_defconfig)
- [`configs/p4linux_qemu_defconfig`](../../configs/p4linux_qemu_defconfig)
- [`docs/esp32p4/milestone-v0.20.0.md`](../../docs/esp32p4/milestone-v0.20.0.md)
- Revision evidence — P4Linux `00b04dc`, `759024a`. Kernel `1e57fe46a`.
