---
id: ADR-0012
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0012 — Keep the RV32 64-bit cycle counter in diagnostics

## Context and problem statement

The BSP needs cycle measurements and rollover checks on real silicon.

## Decision drivers and constraints

Read split RV32 CSRs consistently and preserve the validated SYSTIMER path.

## Considered options

A low-word-only counter would wrap earlier. Linux clocksource integration remains a distinct candidate. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use the existing high-low-high read for diagnostic measurement under the exercised conditions.

**Approval basis** — PROJECT_STATUS.md sections 7 and 8 explicitly retain SYSTIMER and scope the counter to validation.

## Consequences

Measurements are tied to the tested conditions and nominal delay reference.

## Validation

DEBUG95 reports 600,000 stress and benchmark reads, zero errors and regressions, and three rollover checks passing. The cycle-only capture uses a `debug96` archive directory name.

The dedicated DEBUG96 run repeated the diagnostic after RWDT restart with zero read errors or regressions, a passing natural rollover check and unchanged recorder fingerprints. [DEBUG96 validation record](../validation/esp32p4/README.md#debug96-dedicated-physical-run)

**Acceptance and regression criteria** — Repeat monotonicity and rollover checks and compare recorder fingerprints before and after the diagnostic.

## References

- [`bsp/esp32p4/src/p4_cycle.c`](../../bsp/esp32p4/src/p4_cycle.c)
- [`bsp/esp32p4/src/p4_cycle_test.c`](../../bsp/esp32p4/src/p4_cycle_test.c)
- [`PROJECT_STATUS.md`](../../PROJECT_STATUS.md)
- [`backups/debug96-cycle-hardware-pass/serial-cycle-pass.log`](../../backups/debug96-cycle-hardware-pass/serial-cycle-pass.log)
- Revision evidence — No introducing commit identified for the working-tree counter.
