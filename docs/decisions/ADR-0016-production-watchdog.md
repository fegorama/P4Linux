---
id: ADR-0016
status: proposed
validation: not-tested
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0016 — Define production watchdog and reset policy

## Context and problem statement

Controlled RWDT diagnostics establish retention evidence for a specific restart path.

## Decision drivers and constraints

Define ownership through ROM, loader and Linux, including reset-domain and failure behavior.

## Considered options

Compare loader-to-kernel ownership transfer and independent hardware supervision, with the current controlled reset as a validation reference. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Proposal

Evaluate watchdog ownership, expiry stages and diagnostic preservation before enabling a production policy.

**Approval basis** — PROJECT_STATUS.md identifies watchdog consolidation as future work.

## Consequences

An incorrect handoff can introduce reset loops or leave hangs unsupervised.

## Validation

DEBUG76, DEBUG79 and the DEBUG95 archive establish diagnostic reset behavior. Production policy is NOT TESTED.

**Acceptance and regression criteria** — Measure timeout behavior, verify reset attribution, and test boot failures and recorder preservation in each supported reset class.

## References

- [`PROJECT_STATUS.md`](../../PROJECT_STATUS.md)
- [`bootloader/esp32p4/main/loader.c`](../../bootloader/esp32p4/main/loader.c)
- [`bsp/esp32p4/src/p4_flight_recorder.c`](../../bsp/esp32p4/src/p4_flight_recorder.c)
- Revision evidence — See ADR-0010 for diagnostic evidence.
