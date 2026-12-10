---
id: ADR-0017
status: proposed
validation: not-tested
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0017 — Define the prerequisites for SMP

## Context and problem statement

Validated ESP32-P4 Linux milestones use one active core.

## Decision drivers and constraints

Establish inter-core interrupts, cache and memory ordering, PSRAM atomics, timers, PMP and recorder ownership.

## Considered options

Retain single-core support or enable SMP after hardware and Linux prerequisites are demonstrated. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Proposal

Keep single-core bring-up while evaluating prerequisites for enabling SMP.

**Approval basis** — AGENTS.md requires explicit SMP planning. Reviewed milestones establish single-core operation.

## Consequences

SMP would increase concurrency and validation scope across the BSP and kernel.

## Validation

Single-core BOOT08 and BOOT14 provide a regression baseline. SMP is NOT TESTED in the reviewed evidence.

**Acceptance and regression criteria** — Verify secondary-core startup, coherent shared data, cross-core interrupts and sustained workloads before review.

## References

- [`AGENTS.md`](../../AGENTS.md)
- [`docs/esp32p4/milestone-v0.19.0.md`](../../docs/esp32p4/milestone-v0.19.0.md)
- [`docs/esp32p4/milestone-v0.20.0.md`](../../docs/esp32p4/milestone-v0.20.0.md)
- Revision evidence — P4Linux `d2a1dbf`, `759024a` document the single-core baseline.
