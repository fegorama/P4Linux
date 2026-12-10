# DEBUG96 Flight Recorder diagnostic consolidation

| Field | Value |
| --- | --- |
| Scope | Single writer on CPU0, Flight Recorder v1, DEBUG96 monitor and ordinary LP watchdog reset of the HP system. [ADR-0009](../../decisions/ADR-0009-flight-recorder-abi.md) · [ADR-0010](../../decisions/ADR-0010-rwdt-diagnostic-reset.md) |
| Target | Waveshare ESP32-P4-Module-DEV-KIT, ESP32-P4 v1.3, archived DEBUG96 monitor restored after the [APB recovery runs](debug96-timg0-apb-recovery.md). |
| Baselines | [Initialized reference](debug96-reference-rerun.md#initialized-ring-follow-up), [ordinary repeats](debug96-rwdt-repeat.md), [incomplete-write repeats](debug96-incomplete-repeat.md). |
| Evidence | Local `backups/debug96-fr-consolidation.2xRVRT/`. |

## Objective and acceptance

Exercise ordinary reset and deliberately staged incomplete-write recovery
on the same ring and UART connection. Use the existing DEBUG96 monitor.
Open the UART exclusively at 115200 baud with DTR and RTS inactive.
Log the initial output and issue read-only validation before taking any
mutating action. Stop and preserve the log if the ring is unsuitable.
On explicit authorization, initialize only an invalid test ring and
require FR02–FR09 PASS followed by a full, valid 252-event ring.
An observed startup reset at port open is outside the watchdog workload.

Run protected CSR diagnostics and the cycle counter tests with
byte-identical validation reports around those commands. Complete five
pairs of ordinary and staged resets. Keep the port open throughout, and
allow up to 30 seconds from each reset command to the DEBUG96 monitor
banner. Each ordinary reset must produce exactly one 0x09 and preserve
generation, sequence range, counts, CRC32 and FNV-1a. Each deliberately
staged reset must produce exactly one 0x09 and preserve the same staged
state on the two sides of the reset. The append must reuse the staged
sequence and restore the full ring. Fail on the first unexpected reset,
timeout, integrity mismatch or unexpected state change.

The verified factory partition stays installed during the run. The
runner has no flash operations and performs no recovery reset on a
failure. Stop with the retained and UART evidence available if a
checkpoint fails. A future flash recovery would require separate
approval and the archived factory backup.

## Procedure

From the repository root, set `run` to the absolute archive path. With
owner authorization for UART, reset and initialization of an invalid test
ring, run the archived workload with the existing ESP-IDF Python:

```bash
"$HOME/.espressif/python_env/idf5.5_py3.13_env/bin/python" \
    "$run/run-mixed.py" "$run" --initialize-invalid-test-ring
```

The runner derives from the previously validated incomplete-write
runner and adds ordinary reset comparisons and the CSR/cycle checks.
Host verification uses the [existing strict ABI and core
commands](debug96-rebuild.md). Manifest verification and host
ABI/all 12 core tests passed. No firmware source change is required.

## Boundaries

This workload covers the accepted diagnostic ABI and single-writer
protocol, including an explicit invalid-ring initialization path and
staged incomplete publication. It does not characterize arbitrary power
loss, retention across additional reset domains, concurrent writers,
ABI migration or the production recorder reservation. The earlier
invalid header after POWERON remains inconclusive as to the specific
transition that caused it. The historical APB double reset was in an
autonomous BSP profile with the recorder disabled.

## Host and static checks

The reference BIN, ELF and rebuild artifacts matched the archived
manifest. The rebuilt diagnostic ELF places the 8 KiB recorder in
writable NOBITS `.rtc_noinit` at `0x50108080–0x5010a080` with an
exclusive end and 128-byte alignment. This establishes the diagnostic
image allocation. Production LP RAM ownership remains outside the
qualified profile. [Reference rebuild](debug96-rebuild.md)

The sequence exhaustion probe wrote and validated sequence `UINT32_MAX`.
Both the next append and attaching a new writer returned
`P4FR_ERR_SEQ`, leaving the terminal record readable. The monitor
chooses generation 1 for an invalid ring and skips generation zero
when explicitly reformatting a valid ring. Generations identify ring
epochs within the diagnostic protocol and do not provide a globally
monotonic identifier across POWERON. The host exhaustion evidence is
in `check-sequence-limit.c` and `sequence-limit.log`.

The whole-buffer CRC can repeat across different full rings: each
committed record contains its own CRC-derived check word. A host probe
with two distinct synthetic full buffers and the same header produced
the same whole-buffer CRC32. Keep comparing the FNV-1a 64 fingerprint,
sequence range and counts along with CRC32 at each reset checkpoint.

## Physical results

On 2026-12-10, 15:57:08–16:01:15 CET, the single UART session
observed POWERON at open and confirmed an invalid header with a
read-only `v`. The authorized `t` passed FR02–FR09 and produced
generation 1, sequences 3–254 and 252 valid events. The initial
fingerprints were CRC32 `0xcc21afd9` and FNV-1a 64
`0xbd50d946831a5f69`. Protected CSR recovery and the cycle counter
suite passed with both fingerprints unchanged.

Each of the five ordinary and five staged reset commands armed once and
produced exactly one 0x09. Ordinary snapshots matched before and after
reset. Each staged snapshot contained one invalid slot and zero corrupt
slots. Its fingerprints and sequence range matched after reboot. The
subsequent append reused the intended sequence and restored a full ring.

| Pair | Recovered sequence | Staged CRC32 | Staged FNV-1a 64 | Final FNV-1a 64 |
| --- | ---: | --- | --- | --- |
| 1 | 255 | `0xa6af1054` | `0x718dfa62832f9f24` | `0xa001d2e1d21d208d` |
| 2 | 256 | `0xc95e20a9` | `0x3e6da02bc6ff0a2a` | `0x18c5c81fdbd0a829` |
| 3 | 257 | `0x221bdc99` | `0x2c3b976e0228856d` | `0xb261ab1c855e4019` |
| 4 | 258 | `0x4f0f0b00` | `0xa49a3f1cc97a909a` | `0x29eb9c8d025bf6e9` |
| 5 | 259 | `0x9230c049` | `0x9dbfc24c27fd4a95` | `0x56f05d1ca88bdb09` |

The last readback was generation 1, sequences 8–259, 252 valid,
zero invalid and zero corrupt, CRC32 `0xcc21afd9` and FNV-1a 64
`0x56f05d1ca88bdb09`. The raw UART SHA-256 is
`710b8268dc08ec5d0171ab95234d74b2762f5f408fb45d2631409e12c343a8d2`.
The independent verifier reproduced all ten reset attributions and
comparisons. The physical run manifest verified.

**PASS** for the diagnostic Flight Recorder v1 profile under the
approved HP-system RWDT workload. **INCONCLUSIVE** for the exact
origin of the pre-initialization invalid header. **NOT TESTED** for
QEMU, additional reset domains, abrupt publication-time power loss,
concurrent writers and ABI migration. This closes the scoped recorder
qualification. The broader Phase 4 BSP gate and production recorder
qualification remain open.
