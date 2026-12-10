---
id: ADR-0015
status: proposed
validation: not-tested
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0015 — Select the production NOMMU userspace ABI and profile

## Context and problem statement

P4Linux has a validated diagnostic profile and a BusyBox project goal.

## Decision drivers and constraints

Respect NOMMU loading, relocation and process constraints and the board memory budget.

## Considered options

Compare BFLT with uClibc-ng against an FDPIC profile backed by a compatible toolchain and libc. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Proposal

Evaluate the supported executable ABI, libc and BusyBox delivery profile before standardizing it.

**Approval basis** — README.md states the BusyBox goal. PROJECT_STATUS.md leaves final format selection open. v0.19.0 documents the diagnostic baseline.

## Consequences

The chosen ABI affects packaging, compatibility and memory footprint.

## Validation

QEMU BusyBox and native BFLT diagnostics are precursor evidence. The proposed production profile is NOT TESTED in the reviewed milestones.

**Acceptance and regression criteria** — Validate reproducible builds, native interactive login, applets, process semantics and memory use on the board.

## References

- [`README.md`](../../README.md)
- [`PROJECT_STATUS.md`](../../PROJECT_STATUS.md)
- [`docs/esp32p4/milestone-v0.19.0.md`](../../docs/esp32p4/milestone-v0.19.0.md)
- [`docs/esp32p4/milestone-v0.20.0.md`](../../docs/esp32p4/milestone-v0.20.0.md)
- Revision evidence — P4Linux `2d7091d`, `95a46fe`, `d2a1dbf` are precursor references.
