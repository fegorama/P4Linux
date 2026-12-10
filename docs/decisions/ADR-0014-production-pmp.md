---
id: ADR-0014
status: proposed
validation: not-tested
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0014 — Define production PMP isolation

## Context and problem statement

The validated bootstrap mapping enables U-mode execution with broad PSRAM access.

## Decision drivers and constraints

Fit target PMP entry count and granularity and preserve NOMMU userspace execution.

## Considered options

Compare constrained static placement and context-dependent PMP programming against bootstrap permissions. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Proposal

Evaluate a production memory layout and enforce kernel/user boundaries before claiming isolation.

**Approval basis** — Final policy remains open in the v0.19.0 and v0.20.0 known limitations.

## Consequences

Tighter permissions can expose executable loading, signal trampoline and cache-coherency constraints.

## Validation

Bare-metal PMP PASS and BOOT08 bootstrap execution are precursor evidence. Production policy is NOT TESTED.

**Acceptance and regression criteria** — Demonstrate denied accesses to kernel and device regions and successful syscall, signal and userspace regressions.

## References

- [`bsp/esp32p4/src/p4_pmp.c`](../../bsp/esp32p4/src/p4_pmp.c)
- [`docs/esp32p4/milestone-v0.19.0.md`](../../docs/esp32p4/milestone-v0.19.0.md)
- Revision evidence — P4Linux `5e88a2f`, `d2a1dbf` are precursor references.
