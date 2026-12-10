---
id: ADR-0011
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: 2026-12-09
---

# ADR-0011 — Probe optional RISC-V CSRs in a protected diagnostic context

## Context and problem statement

The port needs hardware evidence of available CSRs and controlled illegal-instruction recovery.

## Decision drivers and constraints

Run in the quiescent diagnostic monitor with interrupts disabled and verify restored trap state.

## Considered options

Direct unguarded reads can trap. Static inference leaves silicon behavior untested. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use guarded CSR probing with scoped trap recovery and context restoration.

**Approval basis** — The project owner approved this diagnostic scope on 2026-12-09. The original implementation approval date is unknown.

## Consequences

The diagnostic handler temporarily changes trap context. Runtime use would require a new scope review.

## Validation

DEBUG92 serial capture reports protected CSR tests and context restoration passing. The DEBUG95 archive repeats them around cycle and reset diagnostics.

The dedicated DEBUG96 run confirmed illegal-instruction recovery and restored context after the ordinary RWDT restart, with unchanged recorder fingerprints. [DEBUG96 validation record](../validation/esp32p4/README.md#debug96-dedicated-physical-run)

**Acceptance and regression criteria** — Check intentional illegal-instruction recovery and restoration of the saved trap and interrupt context on the target.

## References

- [`bsp/esp32p4/src/p4_csr_probe.c`](../../bsp/esp32p4/src/p4_csr_probe.c)
- [`bsp/esp32p4/src/p4_trap.c`](../../bsp/esp32p4/src/p4_trap.c)
- [`backups/debug92-csr-hardware-pass/serial.log`](../../backups/debug92-csr-hardware-pass/serial.log)
- Revision evidence — No introducing commit identified for the working-tree probe.
