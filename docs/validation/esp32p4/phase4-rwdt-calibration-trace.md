# Phase 4 RWDT slow-clock calibration trace

| Field | Value |
| --- | --- |
| Run identifier | Phase 4 RWDT calibration trace, 2026-12-10 |
| Requirement | Attribute the extra boot reset while preserving the diagnostic scope of [ADR-0010](../../decisions/ADR-0010-rwdt-diagnostic-reset.md). |
| Baseline | [Startup boundary trace](phase4-rwdt-boot-trace.md), which observed ROM causes 0x9 and 0x10. |
| Source provenance | P4Linux `759024a` plus local BSP changes. ESP-IDF v5.5.1. |
| Evidence | Local `backups/phase4-rwdt-cal.61TNbc/`. |

## Objective and acceptance criteria

Observe RWDT configuration after the SDK's temporary stage-0 setup and
determine whether the calibration call returns before a subsequent reset.
With the archived internal-RC configuration, the linked SDK writes the
temporary stage configuration before selecting the slow-clock source.
The first `slow-src-in` shows the raw configuration and hold at that
boundary. `slow-src-out` brackets source selection. A paired
`cal-in`/`cal-out` records a completed attempt and its raw result. A
zero result followed by another entry establishes a retry. Entry without
a return places the last recorded boundary before completion of that call.

Only the first source selection and first four calibration attempts inside
`esp_clk_init` produce these additional markers. After that limit the
trace cannot distinguish further retries from a later stalled attempt.
ROM output adds startup latency and the last visible UART line can
precede the last operation executed. Hold is a programmed value.

The single-reset requirement remains exactly one 0x9 after one arming
command, followed by a disarmed prompt, a matching factory CRC and
`[TEST] SUCCESS`. An additional reset fails this requirement even when
the diagnostic captures the intended boundary.

## Procedure

Use the [previous build command](phase4-rwdt-boot-trace.md#instrumentation-and-procedure)
with the archived SDK configuration and a fresh build directory. Check
the ELF call sites for both new wraps and verify that the wraps forward
the original arguments and return value. Build with the trace disabled
to check the default-off regression.

The hardware prerequisites are the v1.3 target at `/dev/ttyACM0`,
permission to use the port and authorization to temporarily write the
factory partition. The archived `preflight.sh` reads the partition
table at `0x8000` and the full 1 MiB factory partition at `0x10000`,
checks the board identity, and compares both files against the prior
verified backups before running `board.sh`. The latter verifies the
candidate and recovery manifests, flashes only the application at
`0x10000`, then runs `capture.py` at 115200 baud. The capture sends one
`r` at the first disarmed prompt and records all later ROM causes. The
script restores the archived factory bytes on exit, verifies the full
partition and checks that DEBUG96 reaches its command loop. If automatic
restoration cannot connect, enter ROM download mode with BOOT/RESET and
restore and verify the same factory backup before resuming. After owner
authorization, run from the project root:

```bash
run="$PWD/backups/phase4-rwdt-cal.61TNbc"
previous="$PWD/backups/phase4-rwdt-boot-trace.tH4EP8"
bash "$run/preflight.sh" "$run" "$previous"
```

## Results

| Check | Observed | Result | Evidence |
| --- | --- | --- | --- |
| Candidate compile and relink | GCC 14.2.0 and GNU Binutils 2.43.1 produced a 247,920-byte ESP32-P4 image using the DEBUG28 reference libraries. Image checksum and validation hash verified. | PASS | `relink.log`, `image-info.log`, `candidate.sha256` |
| Linked startup path | ELF32 RISC-V, entry `0x4ff00328`. The stage-0 configuration and write protection calls precede slow-clock selection. The SDK calls both new wrappers. They forward to the original functions. All linked callers of the new wrappers are flash-resident. | PASS | `elf-inspection.log`, `candidate.dis`, `call-sites.log` |
| CMake profiles | Generated compile commands passed with `-Werror`. The two wraps and trace source are present only in the trace-enabled rules. | PASS | `generated-command-check.log` |
| Trace-off regression | Loader object matches after stripping debug data. All 17 allocated ELF sections match the prior trace-off candidate. A raw BIN equality check failed. The follow-up localized differences to the embedded ELF SHA-256, image checksum and appended SHA-256. | PASS for linked payload | `default-regression.log`, `off-link.log`, `off-comparison.log` |
| Full clean SDK rebuilds | Both fresh builds were stopped after validating generated commands and relinking the reference SDK libraries. | NOT TESTED to completion | `build.log`, `build-off.log` |
| Flight Recorder host regression | Strict ABI test and all 12 core tests passed. | PASS | `host-tests.log` |
| Physical calibration boundary | The owner authorized the run after the initial approval block. After 0x9, the SDK changed stage 0 to action 4 with the watchdog enabled. The first calibration entry was the last trace before 0x10. | PASS for diagnostic capture | `candidate-uart.log`, `trace-summary.log` |
| Single reset | One arming command and ROM causes 0x9 and 0x10 before the next disarmed prompt. | FAIL | `candidate-uart.log`, `candidate-timing.jsonl` |
| Autonomous BSP regression | After 0x10, cache-guard clock check and FLASH suite passed, the factory CRC was identical before and after the reset sequence, and the full autonomous suite reached `[TEST] SUCCESS`. | PASS | `candidate-uart.log`, `trace-summary.log` |
| Factory restoration | The full 1 MiB factory partition verified against the pre-test backup. DEBUG96 reached its command loop with FR01-HW PASS. | PASS | `restore-verify.log`, `restored-uart.log` |
| QEMU | No execution on QEMU. The measurements require the physical ESP32-P4 clock and watchdog. | NOT TESTED | — |

The candidate BIN SHA-256 is
`ef916beffde31fcf13ad077173c42b34fc507ef49bf66aa461f192fefff6b1f4`.

## Physical observations

The ESP32-P4 v1.3 partition table and full 1 MiB factory dump matched the
prior verified backup. The candidate was written only at `0x10000`. The
capture sent one `r`. The first boot observed POWERON before arming.
After 0x9, the saved PC `0x4ff0578a` matched the candidate's IRAM wait
loop. The PSRAM test then returned.

| ROM cause | Clock entry CFG0 / hold | After temporary stage-0 setup CFG0 / hold | Calibration result |
| --- | --- | --- | --- |
| 0x1 | `0x00012214` / 200,000 | `0x40012214` / 217,600 | First attempt returned 3,746,598. |
| 0x9 | `0xb007ee00` / 1,500,000 | `0xc007ee00` / 217,600 | First entry recorded. The next marker was reset 0x10. |
| 0x10 | `0x00012214` / 200,000 | `0x40012214` / 217,600 | First attempt returned 3,743,245. |

The SDK left RWDT enabled after 0x9 and changed stage 0 from action 3 to
action 4. Configuration and hold matched at `slow-src-in` and
`slow-src-out` on each boot. The LP slow-clock mux read zero at all
checkpoints. The logged calibration selector `4294967295` is the
unsigned representation of SDK `RTC_CAL_RTC_MUX = -1`. Every first
attempt requested 1,024 cycles.

Relative to the host UART write of `r`, 0x9 was received at 21.473 s,
the first post-0x9 `cal-in` at 23.207 s, and 0x10 at 26.309 s.
The 3.102 s gap includes UART transmission and host buffering.
The console showed neither a calibration return nor a second attempt on
that boot. This localizes the last observed checkpoint to the first
`rtc_clk_cal` call. The exact instruction and readiness or timeout state
inside Timer Group 0 remain unverified.

Both factory CRCs were `0x20792457`, matching the host CRC computed over
the candidate's first 4,096 bytes. The next diagnostic should distinguish
calibration start from the ready/timeout polling interval. The source
change is confined to the optional trace and requires no new ADR.

The restored monitor reported POWERON and an invalid Flight Recorder
header. The capture issued no format command. The candidate UART SHA-256
is `927aa247f4b28d2524c565f646c88c3934497b1e9a5996e2620809ef81d2a96b`.
The restored UART SHA-256 is
`f2a49d5df9a3039f5442c7afddeda5d816199c1427d5f962234f9bcc4d5409c1`.
The remaining hardware artifacts and logs are covered by
`physical-run.sha256`.
