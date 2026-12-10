# Validation record — DEBUG96 repeated ordinary RWDT resets

| Field | Value |
| --- | --- |
| Observed date and scope | 2026-12-10, 12:00:29–12:02:26 CET. Five ordinary RWDT resets within one continuous UART session. [BSP consolidation](../bsp-consolidation.md) · [ADR-0009](../../decisions/ADR-0009-flight-recorder-abi.md) · [ADR-0010](../../decisions/ADR-0010-rwdt-diagnostic-reset.md) |
| Environment | ESP32-P4 silicon v1.3, CPU0, UART at 115200 baud. |
| Firmware | Archived DEBUG96 monitor already installed during the [reference rerun](debug96-reference-rerun.md). BIN SHA-256 `d74647af5520b043e853593c65e68a66265730e4d263362f21e279b41a4df020`. No firmware write during this run. |
| Recovery | Verified prior factory backup and partition table retained in the reference-rerun evidence. On missing monitor output or a wrong reset cause, the harness stops sending commands and preserves the capture. |
| Status | **PASS** for five consecutive ordinary RWDT resets on the valid test ring. |

## Procedure and acceptance

The read-only first attempt captured a ROM `POWERON` startup when reopening the port and an invalid header. The harness stopped before any `w`. This capture is retained in `backups/debug96-rwdt-repeat.NQM5Vx/`.

The second attempt opened the serial port once for the complete run. Its initial capture also reported `POWERON` and an invalid header. The harness reused the authorized `t` initialization of the test ring, waited for the success marker and validated the starting state. For each of five cycles it sent `v → w → v`, waiting after `w` for exactly one ROM reset reason `0x9 (HP_SYS_LP_WDT_RESET)` and the complete monitor command banner. Each pre-reset and post-reset snapshot had to match the initialized generation, sequence range, counts, CRC32 and FNV-1a. A missing marker, changed snapshot, invalid header or unexpected reset reason stops the sequence.

## Results

All ten snapshots were byte-identical to the initialized report. Generation remained 1; sequences remained 3–254; counts remained 252 valid, zero invalid and zero corrupt. CRC32 remained `0xcc21afd9` and FNV-1a 64 remained `0xbd50d946831a5f69`. All five resets reported `0x9 (HP_SYS_LP_WDT_RESET)`.

| Cycle | Host interval from `w` to complete post-reset validation (s) | Result |
| ---: | ---: | --- |
| 1 | 23.376 | PASS |
| 2 | 23.372 | PASS |
| 3 | 23.376 | PASS |
| 4 | 23.373 | PASS |
| 5 | 23.372 | PASS |

The host interval includes arming, restarting the monitor and serial validation. It is not a measurement of the watchdog timeout alone. The POWERON startup occurs before initialization and is outside the five counted resets. The capture establishes ordinary RWDT retention in one continuous session. It does not establish retention across serial reopen, power loss, other reset domains, or repeated staged incomplete writes.

## Evidence

Local `backups/debug96-rwdt-repeat.SDlnL8/` contains the exact runner, raw UART log, per-cycle before / reset / after captures, command timestamps and `run.sha256`. All checksums verified. The raw serial SHA-256 is `d5fc0da681223b52a6b729bcbe8b9f9c7488f6afd8b6ed06cd3d1f8a1140b859`. The command and event log SHA-256 is `3819e38760ab753070e4db0a259a2fe77649411aca938a8cb8069d009fa946ac`.
