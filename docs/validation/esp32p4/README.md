# ESP32-P4 physical validation

Managed release evidence is under [milestone notes](../../esp32p4). DEBUG traces below are local archive paths relative to the project root and may be absent from another checkout. Results apply to the individual recorded checks and configurations. Milestone numbers identify builds or runs in their source records and are independent of roadmap phase numbers.

## Native Linux release milestones

| Reference | Observed scope |
| --- | --- |
| `1cf67c9` / `v0.16.0-native-linux` | First native Linux 6.18 boot recorded in project history. |
| `8aa5a4f` / `v0.17.0-clic-early` | Early Linux CLIC delivery recorded in project history. |
| [v0.18.0](../../esp32p4/milestone-v0.18.0.md) / `4ad6360` | SYSTIMER registration and selection, clockevent registration and early CLIC PASS. Reached PID 1 execution attempt, which failed with a U-mode instruction access fault. |
| [BOOT08](../../esp32p4/milestone-v0.19.0.md) / `d2a1dbf` | Native diagnostic PID 1, eight functional tests and 36 consecutive heartbeats. Bootstrap RWX mapping supplies execution without effective isolation. |
| [BOOT14](../../esp32p4/milestone-v0.20.0.md) / `759024a` | Native UART0 release. Reports 8/8 userspace checks, 10/10 UART diagnostics, 1024/1024 matching bulk TX bytes and 22 consecutive heartbeats over the recorded interval. |

Later traces under `backups/boot21-*-lockup/` and `backups/boot26-ipc-lockup/` record diagnostic work on IPC and concurrency hangs. They should be analyzed with their particular workload, artifacts and run boundaries before drawing a root-cause or resolution conclusion. The earlier bring-up checks do not qualify sustained production workloads.

## Selected archived DEBUG results

| Milestone | Observed result and scope | Local trace |
| --- | --- | --- |
| DEBUG18 | The archived standalone atomic suite reports PASS, including ATOMIC10 at 100,000 iterations. | `backups/debug18-atomic/serial.log` |
| DEBUG19 and DEBUG20 | IRQ reservation checks report PASS. The periodic stress suite records ATOMIC16 failures. | `backups/debug19-atomic-irq-result/serial.log`, `backups/debug20-reverse-order/serial.log` |
| DEBUG21 and DEBUG23 | SYSTIMER rearm reports three failures in four trials. | `backups/debug21-timer-rearm/serial.log`, `backups/debug23-timer-alternating/serial.log` |
| DEBUG24–26 | Each archived standalone rearm run reports zero failures in four trials. | `backups/debug24-timer-mode-transition/serial.log`, `backups/debug25-timer-minimal/serial.log`, `backups/debug26-timer-driver-fix/serial.log` |
| DEBUG27 and DEBUG28 | Standalone rearm stress reports PASS. DEBUG28 also reports periodic atomic stress PASS. Scope is limited to the tested BSP profiles. | `backups/debug27-timer-stress/serial.log`, `backups/debug28-atomic-timer-fixed/serial.log` |
| DEBUG41 | LP RAM read/write and CRC checks report PASS. The trace contains POWERON banners. | `backups/debug41-lpram-physical/serial.log` |
| DEBUG60 | Retention checks report PASS across the logged RWDT resets. | `backups/debug60-retention-regression/serial.log` |
| DEBUG67 | Repeated RWDT reset banners contain ROM saved PCs, with retention checks reporting PASS. | `backups/debug67-pc-recovery-validated/serial.log` |
| DEBUG74 | FR01–FR09 report PASS for physical layout, format, single and sequential writes, wrap, simulated interruption and resume. | `backups/debug74-flight-recorder/serial-validated.log` |
| DEBUG76 and DEBUG79 | Archived traces show RWDT cause `0x9`, a deliberately incomplete slot and successful sequence recovery. Treat the two archives as overlapping evidence unless run identity is established. | `backups/debug76-flight-recorder-rwdt/serial.log`, `backups/debug79-incomplete-recovery/serial.log` |
| DEBUG81 and DEBUG82 | Fingerprint and persistence traces record repeat resets and integrity checks. Independent run provenance and a long-duration qualification result remain unverified. | `backups/debug81-flight-recorder-fnv/serial.log`, `backups/debug82-persistence-stress/serial.log` |
| DEBUG92 | Guarded CSR access, illegal-instruction recovery and restored context report PASS. | `backups/debug92-csr-hardware-pass/serial.log` |
| DEBUG95 | Three cycle runs record 600,000 stress and benchmark reads, zero reported errors and regressions, and three natural rollover checks passing. Nominal-delay frequency is about 360 MHz. The recorder fingerprint remains stable across the corresponding checks. | `backups/debug96-cycle-hardware-pass/serial-cycle-pass.log` and the full trace below. |

[Autonomous BSP baseline audit](phase4-bsp-baseline.md) links the historical SYSTIMER and atomic stress results to the current BSP payload under the DEBUG28 configuration.

## DEBUG96 scenarios in the DEBUG95 archive

The full trace is `backups/debug95-cycle-ready/serial.log`. Its verified SHA-256 is `b332a7a30cfa8797e3a0590341d43e8339e17a0edb40000ef7cc991d79338d32`. The archive contains a separate artifact manifest. The directory named `debug96-cycle-hardware-pass` contains the cycle-only capture. Follow the project milestone names in the [handover](../../../PROJECT_STATUS.md) when labeling the tests.

| Test | Archived observation |
| --- | --- |
| `a → v → w → v → c → y → v` | Lines 264–445 show append, ROM cause `0x9`, preserved generation 1 and range `5..256`, 252 valid events, zero corrupt and FNV-1a `0x18c5c81fdbd0a829` across reset and later CSR/cycle checks. |
| `i → v → a → v` | Lines 453–577 show an incomplete sequence 257 in slot 4, ROM cause `0x9`, 251 valid, one invalid and zero corrupt, with FNV-1a `0x2c3b976e0228856d` across reset. Append recovers sequence 257 and 252 valid events with final FNV-1a `0xb261ab1c855e4019`. |

A subsequent live read-only `v` at 115200 baud confirmed generation 1, range `6..257`, 252 valid, zero invalid or corrupt, CRC32 `0xcc21afd9` and the final FNV-1a above. The live read had no additional reset. The archived runs support PASS for both exercised reset scenarios. A later dedicated run is recorded below. The incomplete-write case deliberately leaves a slot uncommitted before arming RWDT. See [reset scope](../../hardware/watchdog-and-reset.md).

For a dedicated run, capture serial before the first command. Send commands individually and wait for the ROM banner and recorder prompt after `w` and `i`. Record the initial state, and reserve `t` for explicitly initializing an invalid or intentionally discarded buffer. Compare the actual pre-reset and post-reset values from the same run. Use the [run template](../TEMPLATE.md).

## DEBUG96 dedicated physical run

**Result** — PASS, 2026-12-09 at 18:33:32–18:34:29 CET. Captured both approved sequences continuously at 115200 8N1 with the installed diagnostic firmware. Both ROM banners reported `rst:0x9 (HP_SYS_LP_WDT_RESET)`, saved PC `0x4000b454`, silicon v1.3 and an ESP-IDF v5.5.1 second-stage bootloader.

| Checkpoint | Generation | Sequence range | Valid / invalid / corrupt | CRC32 | FNV-1a 64 |
| --- | --- | --- | --- | --- | --- |
| Initial `v` | 1 | 6..257 | 252 / 0 / 0 | `0xcc21afd9` | `0xb261ab1c855e4019` |
| After append, before and after `w`, and after `c` and `y` | 1 | 7..258 | 252 / 0 / 0 | `0xcc21afd9` | `0x29eb9c8d025bf6e9` |
| Before and after reset from `i` | 1 | 8..258 | 251 / 1 / 0 | `0x9230c049` | `0x9dbfc24c27fd4a95` |
| After recovery append | 1 | 8..259 | 252 / 0 / 0 | `0xcc21afd9` | `0x56f05d1ca88bdb09` |

`c` reported successful illegal-instruction recovery and restored context. `y` reported zero errors and regressions, with a successful natural rollover. The incomplete-write command invalidated slot 6 for sequence 259. Recovery reused sequence 259.

Evidence is stored in the Git-ignored directory `backups/debug96-rwdt-validation/`. `20261209T173332Z-serial.log` has SHA-256 `b0013925a321edc0f4be720ce79c3f4f30ab86c2ce1dd9398d295f9bd7a88feb`. The adjacent command log and `SHA256SUMS` identify command order and byte offsets. The local diagnostic BIN matched the DEBUG95 archive by SHA-256 (`d74647af5520b043e853593c65e68a66265730e4d263362f21e279b41a4df020`). The installed image was identified through monitor and boot output. Flash contents were not read back.

This result covers the two exercised RWDT scenarios on that diagnostic profile. See [ADR-0009](../../decisions/ADR-0009-flight-recorder-abi.md), [ADR-0010](../../decisions/ADR-0010-rwdt-diagnostic-reset.md), [ADR-0011](../../decisions/ADR-0011-protected-csr-diagnostics.md) and [ADR-0012](../../decisions/ADR-0012-cycle-counter-diagnostics.md).

## DEBUG96 diagnostic rebuild

Two fresh Phase 4 builds reproduced the executable contents and retained-memory layout. The [build validation record](debug96-rebuild.md) records the artifact hashes, metadata differences and host regressions.

## Phase 5 Linux clockevents

The [Phase 5 SYSTIMER validation record](phase5-linux-systimer.md) scopes the archived BOOT26 periodic result and records PASS for the paired periodic and one-shot hardware runs.

## DEBUG96 reference rerun

The [read-only reference run](debug96-reference-rerun.md) confirmed recorder placement, protected CSR recovery and natural cycle rollover. The already-invalid recorder header prevented fingerprint comparison in the first run. The [initialized-ring follow-up](debug96-reference-rerun.md#initialized-ring-follow-up) passed the hardware recorder tests and the fingerprint comparison.

The [five-reset ordinary RWDT regression](debug96-rwdt-repeat.md) passed in one continuous serial session with unchanged recorder state and fingerprints.

The [five-cycle incomplete-write recovery run](debug96-incomplete-repeat.md) passed after authorized ring initialization in a continuous UART session.

## SPI flash clock witness

The [cache-suspended SYSTIMER witness](phase4-flash-clock.md) passed on ESP32-P4 v1.3 with the DEBUG28 autonomous regressions. Stuck-command recovery remains blocked. The DEBUG96 factory image was restored and verified.
