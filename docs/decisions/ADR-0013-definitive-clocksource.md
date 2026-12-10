---
id: ADR-0013
status: proposed
validation: not-tested
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0013 — Evaluate the long-term Linux clocksource

## Context and problem statement

Cycle diagnostics provide a candidate for a future Linux clocksource.

## Decision drivers and constraints

DEBUG96 preserves SYSTIMER. Linux requires proven monotonic time through supported operating states.

## Considered options

Retain SYSTIMER, use cycle reads for profiling only, or evaluate a cycle-based clocksource with SYSTIMER clockevents. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Proposal

Keep the existing baseline while evaluating whether the cycle counter can serve as a clocksource. Selection remains open.

**Approval basis** — PROJECT_STATUS.md leaves the definitive selection open.

## Consequences

Frequency changes, idle, reset, privilege access and future SMP affect eligibility.

## Validation

DEBUG95 validates a diagnostic read. Linux clocksource behavior for this candidate is NOT TESTED in the reviewed evidence.

**Acceptance and regression criteria** — Establish frequency and idle behavior, independent-reference drift, rollover, access context and timer regressions before review.

## References

- [`PROJECT_STATUS.md`](../../PROJECT_STATUS.md)
- [`bsp/esp32p4/src/p4_cycle.c`](../../bsp/esp32p4/src/p4_cycle.c)
- [`docs/esp32p4/milestone-v0.18.0.md`](../../docs/esp32p4/milestone-v0.18.0.md)
- Revision evidence — See ADR-0005 and ADR-0012 for baseline and precursor references.
