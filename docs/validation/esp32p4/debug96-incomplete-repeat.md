# Validation record — DEBUG96 repeated incomplete-write recovery

| Field | Value |
| --- | --- |
| Run identifier | DEBUG96, Phase 4. Physical run on 2026-12-10, 13:07:13–13:09:14 CET. |
| Scope | Five consecutive staged incomplete writes and recovery appends on a full dedicated test ring. [ADR-0009](../../decisions/ADR-0009-flight-recorder-abi.md) · [ADR-0010](../../decisions/ADR-0010-rwdt-diagnostic-reset.md) |
| Target | Waveshare ESP32-P4-Module-DEV-KIT, archived DEBUG96 monitor, UART 115200 8N1. |
| Artifact | Use the installed reference image, BIN SHA-256 `d74647af5520b043e853593c65e68a66265730e4d263362f21e279b41a4df020`. [Installation evidence and recovery backup](debug96-reference-rerun.md) |
| Regression baseline | [One staged incomplete write](README.md#debug96-dedicated-physical-run) and [five ordinary RWDT resets](debug96-rwdt-repeat.md). |
| Status | **PASS** for five consecutive incomplete-write recovery cycles. |

## Objective and acceptance

Exercise repeated invalidation and recovery of successive ring slots using the existing monitor. Five cycles match the ordinary-reset workload length and exercise five consecutive slots, including a wrap if the starting slot lies near the end. Use a single UART connection throughout. Allow up to 6 seconds per validation or append and 30 seconds from `i` to the complete monitor banner, based on the ordinary reset capture.

Let `L..H` be the contiguous sequence range of the initial full ring in a cycle. Require `1 <= L`, `H - L = 251` and `H <= UINT32_MAX - 5` before the first cycle. Compare generation and both full-buffer fingerprints at the points shown below.

| Command | Required result |
| --- | --- |
| `v` | Valid header, 252 valid, zero invalid and zero corrupt, integrity PASS. From cycle 2 onward the complete report must match the preceding recovery report. |
| `i` | A staged write at sequence `H+1` and zero-based slot `H % 252`. Read the validation report **after** the incomplete-write marker and **before** the arming marker. Require `L+1..H`, 251 valid, one invalid, zero corrupt, integrity PASS and the starting generation. Record CRC32 and FNV-1a 64 from this report. |
| Wait for reboot | Exactly one ROM reason `rst:0x9 (HP_SYS_LP_WDT_RESET)` after arming. Wait for the DEBUG96 monitor banner and its final cycle-counter command line. |
| `v` | Match the staged report across reset, including generation, range, counts, CRC32 and FNV-1a 64. |
| `a` | Report `Recovered next sequence: H+1` with the computed number, then `L+1..H+1`, 252 valid, zero invalid, zero corrupt, integrity PASS and unchanged generation. Record both fingerprints. |
| `v` | Match the append report in full. Treat this as the baseline for the next cycle. |

For a starting range of `3..254`, the five staged sequences are 255 through 259, slots 2 through 6, and the final range is `8..259`. Fingerprints are compared within each cycle and at cycle boundaries because slot contents change during the workload.

## Procedure

Use the installed archived monitor. No source changes, build or flash are required. On the hardware host, verify the UART path and use a terminal with exclusive access. For the reference port:

```bash
run=$(mktemp -d backups/debug96-incomplete-repeat.XXXXXX) &&
picocom --baud 115200 --databits 8 --parity n --stopbits 1 --flow n \
    --noreset --lower-dtr --lower-rts --logfile "$run/serial.log" /dev/ttyACM0
```

Open the capture once and send an initial read-only `v`. Confirm that the ring is the dedicated test ring before sending any mutating command. If the header is invalid or the ring differs from the required baseline, preserve the capture and stop. If initialization is needed, obtain authorization before issuing `t` and verify FR02–FR09 and a full ring with `v` in the same session before the first reset. A POWERON at serial open is recorded outside the cycles.

Send the commands in the table one at a time after the preceding checks pass. Record the command order, cycle numbers, UTC timestamps and checkpoints alongside the raw UART log. Stop on the first mismatch, unexpected reset or timeout and preserve the log. If communication stalls after `i`, leave the port open until the reset window expires. Preserve the staged evidence before any append, manual reset or format. Use the existing factory backup from the reference run if firmware recovery becomes necessary, with separate approval for flashing. Record hashes for the capture and session notes.

## Results and limitations

| Check | Observation | Result |
| --- | --- | --- |
| Host ABI and recorder core | Compiled with C11 and `-Wall -Wextra -Werror` using the [existing commands](debug96-rebuild.md). The ABI check and all 12 core tests passed, including interrupted write, context reconstruction and resume. | PASS |
| Historical evidence | Both capture manifests verified. The archived staged case exhibited the expected slot, reset cause, matching staged fingerprints and recovery append. The five-reset archive remains the ordinary-reset baseline. | PASS for archived scope |
| New physical workload | The first preflight stopped at an invalid header. The authorized follow-up initialized the ring and completed all five cycles. | PASS |
| QEMU | No execution in this increment. | NOT TESTED |

Preflight evidence is in local `backups/debug96-incomplete-repeat.u2EJW0/`. The runner, capture and events log passed manifest verification. The serial SHA-256 is `91c6b51ed31abe53c18bc5afc043b899adbf5e3e8adabd16d0a0a1eab32a32fe`. The source of the POWERON startup and the time at which the header became invalid remain undetermined.

The workload covers a deliberately uncommitted record followed by an attributed RWDT reset. Abrupt power loss, other write interruption points and other reset domains remain unqualified.

## Physical preflight on 2026-12-10

The host exposed `/dev/ttyACM0` outside the execution sandbox. The capture opened the
UART at 12:05:53 UTC and recorded ROM reset cause `0x1 (POWERON)`. The monitor
reported `FR01-HW Physical layout: PASS` followed by `Invalid header`. At
12:05:56 UTC the read-only `v` independently returned `Invalid header`.
The harness stopped before `i` and issued neither `t` nor `a`. The timing of
the observed startup does not establish what caused the POWERON reset.

Raw serial output, checkpoint notes, the harness and their verified SHA-256
manifest are in the local archive `backups/debug96-incomplete-repeat.5BR3DK/`.
The host ABI check and all 12 recorder core tests passed again with the existing
strict build flags. The owner subsequently authorized initialization of the dedicated ring.

## Authorized physical run on 2026-12-10

One continuous UART session captured POWERON and an invalid header before the
workload. The authorized `t` passed FR02–FR09. The starting report matched the
ordinary RWDT reference at generation 1, sequences 3–254 and 252 valid events,
CRC32 `0xcc21afd9` and FNV-1a 64 `0xbd50d946831a5f69`.

Each cycle recorded exactly one ROM `0x9 (HP_SYS_LP_WDT_RESET)` after arming.
Each staged report retained 251 valid events, one invalid slot and zero corrupt
events. The post-reset report matched the staged generation, range, counts and
both fingerprints. Append reused the staged sequence and each final `v`
matched the append report, restoring 252 valid events with zero invalid or
corrupt events. Generation remained 1 and integrity passed at every checkpoint.
The recovered CRC32 was `0xcc21afd9` for all five cycles.

| Cycle | Staged sequence / slot | Staged range | Staged CRC32 | Staged FNV-1a 64 | Recovered range | Recovered FNV-1a 64 |
| ---: | --- | --- | --- | --- | --- | --- |
| 1 | 255 / 2 | 4..254 | 0xa6af1054 | 0x718dfa62832f9f24 | 4..255 | 0xa001d2e1d21d208d |
| 2 | 256 / 3 | 5..255 | 0xc95e20a9 | 0x3e6da02bc6ff0a2a | 5..256 | 0x18c5c81fdbd0a829 |
| 3 | 257 / 4 | 6..256 | 0x221bdc99 | 0x2c3b976e0228856d | 6..257 | 0xb261ab1c855e4019 |
| 4 | 258 / 5 | 7..257 | 0x4f0f0b00 | 0xa49a3f1cc97a909a | 7..258 | 0x29eb9c8d025bf6e9 |
| 5 | 259 / 6 | 8..258 | 0x9230c049 | 0x9dbfc24c27fd4a95 | 8..259 | 0x56f05d1ca88bdb09 |

The final observed range was 8–259. Local `backups/debug96-incomplete-repeat.KfmWmh/` holds the exact harness,
raw UART, timestamped actions, per-cycle reports and verified SHA-256 manifest.
The raw UART SHA-256 is `6a388617d6cd537ad554e69908b933cfc040e2e4fea186b210e30f5744c70055`.

## Independent repeat on 2026-12-10

**PASS** from 13:25:35 to 13:27:36 CET using the installed DEBUG96 monitor.
The read-only preflight at 13:24 CET captured POWERON, FR01-HW PASS and an
invalid header returned by `v`. It stopped before sending a mutating command.
Preflight evidence and its verified manifest are in local
`backups/debug96-incomplete-repeat.u2EJW0/`. The startup capture does not
establish the cause of the POWERON event or when the header became invalid.

The owner authorized initializing the dedicated test ring. The repeat opened
one UART connection, captured POWERON before the counted cycles and ran
`t` after confirming the invalid header. FR02–FR09 passed. The initialized
report, all five staged states and all five recovered states matched the
values above. Each armed reset reported `0x9`, each post-reset report
matched both staged fingerprints, and each append reused its staged sequence.
The final report showed generation 1, sequences 8–259, 252 valid events,
zero invalid and zero corrupt, CRC32 `0xcc21afd9` and FNV-1a 64
`0x56f05d1ca88bdb09`.

The host interval from sending `i` to validating the recovered ring was
23.462–23.468 seconds across the five cycles. It includes serial exchange,
reset and append. There was no build, firmware write or QEMU execution.

Local `backups/debug96-incomplete-repeat.wIUus3/` contains the exact runner,
checkpoint reports, raw UART, timestamped actions, verification script and
verified SHA-256 manifest. The raw UART SHA-256 is
`650b06da256382991e848036ecca5c0656548b505f7dd20fa2ce773e18f39f4d`.
