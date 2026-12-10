---
id: ADR-0006
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0006 — Use bootstrap PMP permissions for native U-mode bring-up

## Context and problem statement

The native kernel reached PID 1 execution but encountered a U-mode instruction access fault.

## Decision drivers and constraints

M-mode kernel, U-mode userspace and PSRAM instruction visibility.

## Considered options

A restrictive final PMP layout requires a separate design and fault-based validation. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use the v0.19.0 bootstrap PMP PSRAM RWX mapping to enable native userspace. Keep instruction-cache synchronization in the architecture path.

**Approval basis** — The v0.19.0 milestone explicitly describes the bootstrap mapping and provisional cache synchronization.

## Consequences

The bootstrap mapping grants broad access. It provides no effective kernel/userspace isolation.

## Validation

BOOT08 reports PID 1, system calls, process creation and signals passing. Bare-metal PMP tests cover a different mapping.

**Acceptance and regression criteria** — Repeat native PID 1, signal return and instruction visibility tests after mapping or cache changes.

## References

- [`bsp/esp32p4/src/p4_pmp.c`](../../bsp/esp32p4/src/p4_pmp.c)
- [`docs/esp32p4/milestone-v0.19.0.md`](../../docs/esp32p4/milestone-v0.19.0.md)
- Revision evidence — P4Linux `d54a22d`, `5e88a2f`, `7e13559`, `d2a1dbf`. Kernel `5a769cb9d`, `3d037cf6d`.
