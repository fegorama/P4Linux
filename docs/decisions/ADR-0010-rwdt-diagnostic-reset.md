---
id: ADR-0010
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: 2026-12-09
---

# ADR-0010 — Use RWDT to exercise retained diagnostic state

## Context and problem statement

Retention testing needs an attributable reset with observable pre-reset and post-reset state.

## Decision drivers and constraints

Capture ROM reset cause and observe retained bytes across the reset.

## Considered options

Software restart and power cycling exercise different reset conditions and require separate evidence. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Use stage-0 RWDT as the controlled diagnostic reset path using the current monitor implementation.

**Approval basis** — The project owner approved this diagnostic scope on 2026-12-09. The original implementation approval date is unknown.

## Consequences

The test temporarily invalidates one ring slot in the incomplete-write scenario. Diagnostic results leave production watchdog policy open.

## Validation

DEBUG76 and DEBUG79 capture RWDT recovery. The DEBUG95 archive contains both DEBUG96 scenarios, with ROM cause `0x9`, matching fingerprints across each reset and recovery of sequence 257. A later live `v` matched the final fingerprint `0xb261ab1c855e4019`.

The dedicated DEBUG96 run captured two ROM reset reasons of `0x9` and recovered the incomplete sequence 259. [DEBUG96 validation record](../validation/esp32p4/README.md#debug96-dedicated-physical-run)

**Acceptance and regression criteria** — Compare generation, counts, sequence range, CRC and FNV before and after each reset. Verify recovery of the deliberately incomplete sequence.

## References

- [`bsp/esp32p4/src/p4_flight_recorder.c`](../../bsp/esp32p4/src/p4_flight_recorder.c)
- [`backups/debug76-flight-recorder-rwdt/serial.log`](../../backups/debug76-flight-recorder-rwdt/serial.log)
- [`backups/debug79-incomplete-recovery/serial.log`](../../backups/debug79-incomplete-recovery/serial.log)
- [`backups/debug95-cycle-ready/serial.log`](../../backups/debug95-cycle-ready/serial.log)
- Revision evidence — No introducing commit identified for the working-tree monitor.

The [five-reset ordinary RWDT regression](../validation/esp32p4/debug96-rwdt-repeat.md) passed in one continuous serial session with unchanged recorder state and fingerprints.
