---
id: ADR-0007
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0007 — Use BFLT and uClibc-ng for the native diagnostic initramfs

## Context and problem statement

Bring-up needs a reproducible NOMMU userspace that exercises real kernel services.

## Decision drivers and constraints

Work within the tested NOMMU loader and toolchain constraints.

## Considered options

The reference assembly `/init` and FDPIC evaluation address different stages of userspace development. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use BFLT with uClibc-ng for the v0.19.0 diagnostic initramfs. Scope the choice to the validated profile.

**Approval basis** — The v0.19.0 milestone records the deployed binary format and libc.

## Consequences

This profile supplies syscall, process, signal and sleep regressions. It leaves the distribution-wide executable ABI open.

## Validation

BOOT08 reports eight functional diagnostics passing and 36 consecutive heartbeats.

**Acceptance and regression criteria** — Reproduce initramfs packaging and verify PID 1 and diagnostic completion on the board.

## References

- [`sdk/p4linux.mk`](../../sdk/p4linux.mk)
- [`docs/esp32p4/milestone-v0.19.0.md`](../../docs/esp32p4/milestone-v0.19.0.md)
- Revision evidence — P4Linux `95a46fe`, `d2a1dbf`.
