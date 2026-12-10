# Validation record — DEBUG96 reference monitor rerun

| Field | Value |
| --- | --- |
| Run identifier and observed date | DEBUG96 reference rerun, 2026-12-10, 11:55:25–11:55:37 CET |
| Scope | Phase 4 read-only monitor sequence `v → c → y → v`; [BSP consolidation](../bsp-consolidation.md), [ADR-0009](../../decisions/ADR-0009-flight-recorder-abi.md), [ADR-0011](../../decisions/ADR-0011-protected-csr-diagnostics.md), [ADR-0012](../../decisions/ADR-0012-cycle-counter-diagnostics.md) |
| Environment | ESP32-P4 silicon v1.3, CPU0, UART at 115200 baud. ROM startup reported `rst:0x1 (POWERON)`. |
| Artifact provenance | Flashed the exact archived BIN from `backups/debug95-cycle-ready/`, SHA-256 `d74647af5520b043e853593c65e68a66265730e4d263362f21e279b41a4df020`. Esptool v4.14.0 reported verified written data. The application partition was the only region written. |
| Evidence | Local `backups/debug96-reference-rerun.mu9eEc/` contains serial, UTC command/offset log, individual command outputs, flashing log, runner and manifests. Serial SHA-256 `4218b9de4192b03c261b89d7915de9b3a09fe1234249652258cc09bb0cd4ff99`. |
| Recovery | The pre-write partition table matched the captured Phase 5 table. The full 1 MiB factory partition was backed up and starts with the verified previous Linux loader. Backup SHA-256 `ee15a9519034f7c8f5c8fa4f0c792ce63ef659f5bcd974da5ef0aaebd2cabe0d`. |
| Status | CSR, cycle and recorder placement PASS. Recorder fingerprint comparison BLOCKED by invalid initial header. Prior DEBUG96 RWDT evidence retains its scoped PASS. |

## Procedure and acceptance

Verify archive and recovery hashes. Write the archived diagnostic BIN at the verified factory offset `0x10000` and capture the monitor boot after an RTS reset. Execute only `v → c → y → v`, waiting for each result. Require a valid recorder with identical generation, range, counts, CRC and FNV, successful illegal-instruction recovery and restored CSR context, and zero cycle read errors or regressions with a passing natural rollover. The runner is archived as `run-reference.py`. No RWDT or recorder-format command was sent.

## Results

| Check | Observed | Result |
| --- | --- | --- |
| Physical placement | Monitor reported 8192 bytes at `0x50108080` and `FR01-HW Physical layout: PASS`. | PASS |
| First and last recorder validation | Both returned `Invalid header`. No generation, range, counts or fingerprints were available. | BLOCKED for equivalence |
| Guarded CSR recovery | One recovered exception, illegal-instruction recovery PASS and context restoration PASS. | PASS |
| Cycle reads and natural rollover | 100,000 stress reads and 100,000 benchmark reads with zero errors, zero reported stress regressions. Natural rollover crossed `0x00000000fffbc8d8` to `0x000000010001475c` and CYCLE06 passed. | PASS |

The ring header was already invalid in the initial boot dump. This run establishes neither when the retained state became invalid nor what happened to it during the transition from the previous Linux profile. The observed reset cause was POWERON, distinct from the RWDT resets in the original DEBUG96 run. The board remains at the DEBUG96 monitor with the invalid state untouched by the command sequence. The next controlled increment needs a valid reference ring. Initializing a test ring would overwrite the current LP RAM recorder contents and requires an explicit decision before issuing `t`.

## Initialized-ring follow-up

**Result** — PASS for the read-only fingerprint comparison after owner-authorized initialization, 2026-12-10, 11:57:38–11:57:50 CET. The archived monitor remained installed. The capture includes a ROM `POWERON` startup at serial-open time, before the invalid-header check and initialization. The harness did not explicitly pulse RTS on this run. There is one ROM startup in the capture and no intervening startup between the comparison samples. The capture does not establish the cause of the serial-open startup.

The runner first verified `Invalid header`, issued `t` once, waited for FR02–FR09 to pass, then issued `v → c → y → v`. Both validations reported integrity PASS and produced byte-identical output:

| Field | Before and after |
| --- | --- |
| Generation | 1 |
| Sequences | 3–254 |
| Valid / invalid / corrupt | 252 / 0 / 0 |
| Buffer CRC32 | `0xcc21afd9` |
| FNV-1a 64 | `0xbd50d946831a5f69` |

The protected illegal-instruction probe recovered and restored context. Cycle stress and benchmark each completed 100,000 reads with zero errors and zero stress regressions. CYCLE06 passed after crossing from `0x00000000fffd2cb0` to `0x000000010002ab34`. No RWDT command or firmware write was issued during this follow-up. The comparison qualifies the initialized ring during one monitor session, with reset-retention qualification tracked separately.

Evidence is in local `backups/debug96-initialized-reference.LxKtWe/`, including the runner, raw serial log, command offsets and per-command outputs. The serial SHA-256 is `912154c2f68ee1d4834769254b83caddb5cc486c9280db4664ad19e5c8537c4e`. `run.sha256` verified.

For a separate repeated-RWDT increment, verify the input ring at session start and keep the serial connection open through all measurements. A candidate workload is five consecutive ordinary `w` resets, each with a pre-reset and post-reset `v`, ROM cause `0x9`, unchanged generation, range, counts and both fingerprints. Preserve logs on any failure. The invalid-header condition should be resolved before starting any reset count.
