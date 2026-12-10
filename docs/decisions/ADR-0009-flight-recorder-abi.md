---
id: ADR-0009
status: accepted
validation: pass
recorded: 2026-12-09
decision-date: 2026-12-09
---

# ADR-0009 — Retain a versioned flight recorder ring in LP RAM

## Context and problem statement

The diagnostic monitor needs records that survive the exercised watchdog restart.

## Decision drivers and constraints

Bounded footprint, auditable binary layout and recoverable interrupted writes.

## Considered options

A volatile buffer loses reset evidence. Flash logging introduces write latency and endurance considerations. This comparison is retrospective or prospective where the historical option discussion is unavailable.

## Decision outcome

Adopt the implemented v1 diagnostic ABI with an 8 KiB RTC no-init ring, 252 slots, checksum-backed commits and reconstruction from valid sequences.

**Approval basis** — The project owner approved this diagnostic scope on 2026-12-09. The original implementation approval date is unknown.

## Consequences

The ABI fixes layout and reserves LP RAM. The diagnostic protocol's evidence covers its exercised writer context and reset scenarios.

## Validation

DEBUG74 reports ring format, overwrite and simulated recovery. The DEBUG95 archive also records integrity during the planned DEBUG96 sequences.

The dedicated DEBUG96 run preserved both recorder fingerprints across each exercised reset and restored the full ring by appending sequence 259. [DEBUG96 validation record](../validation/esp32p4/README.md#debug96-dedicated-physical-run)

The [mixed DEBUG96 qualification](../validation/esp32p4/debug96-fr-consolidation.md) passed ten attributed resets in one session, including five staged writes with exact recovery. It also documents explicit invalid-ring initialization and host sequence-exhaustion behavior for the accepted diagnostic ABI.

**Acceptance and regression criteria** — Verify layout, format, circular overwrite, integrity and partial-write recovery. Define writer concurrency and ABI migration before expanding scope.

## References

- [`include/p4linux/p4fr_abi.h`](../../include/p4linux/p4fr_abi.h)
- [`lib/p4fr/p4fr_core.c`](../../lib/p4fr/p4fr_core.c)
- [`bsp/esp32p4/src/p4_flight_recorder.c`](../../bsp/esp32p4/src/p4_flight_recorder.c)
- [`backups/debug74-flight-recorder/serial-validated.log`](../../backups/debug74-flight-recorder/serial-validated.log)
- [`backups/debug95-cycle-ready/serial.log`](../../backups/debug95-cycle-ready/serial.log)
- Revision evidence — No introducing commit identified. The ABI and core are present in the working tree.
