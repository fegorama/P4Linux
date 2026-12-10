---
id: ADR-0005
status: accepted
validation: partial
recorded: 2026-12-09
decision-date: unknown
---

# ADR-0005 — Use SYSTIMER for the native Linux timing baseline

## Context and problem statement

Linux requires a native time base and interrupt-driven clock events.

## Decision drivers and constraints

Keep elapsed time, timer events and interrupt routing verifiable on board.

## Considered options

The cycle counter remains a diagnostic. CLINT applies to QEMU virt. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use the 52-bit, 16 MHz SYSTIMER for clocksource and sched_clock, with native clockevents through CLIC. Retain this baseline during DEBUG96.

**Approval basis** — The v0.18.0 milestone documents the implementation and PROJECT_STATUS.md preserves it during DEBUG96.

## Consequences

Registration, periodic delivery and one-shot rearm are evidenced. Independent clocksource calibration and long-duration behavior remain open.

## Validation

v0.18.0 reports clocksource selection, clockevent registration and early CLIC PASS. BOOT08 reports timer and sleep PASS. BOOT26 adds IRQ 27 counter samples from a periodic-only kernel. The [Phase 5 validation record](../validation/esp32p4/phase5-linux-systimer.md) gives the measured count delta, timestamp limits and the one-shot test criteria.

The dedicated Phase 5 physical run measured 250.018–250.039 IRQ/s against host time and completed 30 sleeps in one-shot mode with zero recorded hrtimer hangs. [Physical run](../validation/esp32p4/phase5-linux-systimer.md#dedicated-physical-run)

**Acceptance and regression criteria** — Measure actual event delivery and exercise Linux one-shot, rearm and long-duration behavior.

## References

- [`bsp/esp32p4/src/p4_systimer.c`](../../bsp/esp32p4/src/p4_systimer.c)
- [`docs/esp32p4/milestone-v0.18.0.md`](../../docs/esp32p4/milestone-v0.18.0.md)
- [`docs/esp32p4/milestone-v0.19.0.md`](../../docs/esp32p4/milestone-v0.19.0.md)
- Revision evidence — P4Linux `f11e3b4`, `1f2f547`, `c3504d6`, `4ad6360`. Kernel `262404e76`, `dff43e33d`, `e90cc5635`, `ff300e7d0`.
