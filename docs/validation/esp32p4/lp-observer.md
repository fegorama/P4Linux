# Standalone LP CPU observer qualification

| Field | Value |
| --- | --- |
| Scope | ADR-0022, isolated hardware observation of a parked CPU0 |
| Environment | Waveshare ESP32-P4-Module-DEV-KIT, ESP32-P4 v1.3, ESP-IDF 5.5.1 |
| Baseline | Flight Recorder at `[0x50108080, 0x5010a080)`, known single-trigger RWDT recovery |
| Status | PASS for standalone LP observation and RWDT retention |

## Objective and acceptance criteria

Start the LP CPU using the SDK's LP ROM support and confirm a
32-bit ready indication. After CPU0 masks interrupts and enters a
known SRAM loop, require the LP CPU to sample a PC in that exact
linked interval and commit the sample over the shared LP SRAM
interface. Require recovery over one `0x09` RWDT reset, a matching
sample check word and unchanged recorder fingerprint.

The ESP32-P4 LP CPU is RV32 and can access HP memory and peripheral
resources when powered. The SDK supplies the Debug Assistant register
names and the CPU0 enable operations. Access to the CPU0 PC register
from the LP core is an acceptance check on this silicon.
[ESP32-P4 v1.3 TRM](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=190)

## Procedure

The project in `tests/esp32p4/lp-observer` builds both ELF images.
It reserves the lower LP SRAM for the existing Flight Recorder and
allocates 4096 bytes for the LP program, sample and stack. Inspect
the actual linker symbols and ELF segments before touching flash.
ESP-IDF interrupt and task watchdog handling are disabled in this
standalone test image, where CPU0 intentionally parks with interrupts
masked. The diagnostic RWDT remains armed with the established
1500000-tick system reset profile.

From the repository root, with the archived run path in `run`:

```bash
source third-party/esp-idf/export.sh
idf.py -C tests/esp32p4/lp-observer -B "$run/build" \
    -D "SDKCONFIG=$run/sdkconfig" -D IDF_TARGET=esp32p4 build
python3 tests/esp32p4/lp-observer/check_layout.py \
    "$run/build/p4linux_lp_observer.elf" \
    "$run/build/esp-idf/main/lp_observer/lp_observer.elf"
```

Stage the verified candidate as `candidate/p4linux_lp_observer.bin`
and record its digest in `preflight.sha256`. Under `board/`, stage
the original images as `partitions-before.bin`, `factory-before.bin`
and `linux-before.bin`, along with the prior board identification
log as `recovery-origin.log`. Record their digests in
`board/recovery.sha256`. The runner verifies the original flash
contents, chip revision and MAC over UART before writing only the
candidate app at `0x10000`. It captures UART at 115200 baud, restores
factory on exit and verifies all three original regions.

```bash
bash tests/esp32p4/lp-observer/run-board.sh "$run"
```

The expected transcript contains `P4LP ARM`, exactly one
`rst:0x9`, a matching `P4LP RECOVER` record and `P4LP RESULT PASS`.
A missing ready indication, unreadable observation register,
nonmatching PC, corrupt record or failed recovery leaves the
qualification incomplete. No Linux pipeline executes in this
standalone image.

## Observed results, 2026-12-14

The build succeeded with ESP-IDF 5.5.1 and GCC 14.2. Both ELF
images were RV32, with the LP core built for RV32IMAC/ILP32.
The copied LP image and its reserved allocation started at
`0x5010a200`, above the Flight Recorder end at `0x5010a080`.
The CPU0 image masked interrupts and published the request by a
32-bit store before entering `[0x4ff013bc, 0x4ff013be)`.

| Check | Observation |
| --- | --- |
| LP startup and arm | One `P4LP ARM` after LP readiness |
| LP sample | PC `0x4ff013bc`, SP `0x4ff10fa0`, last-exception register `0x00000000` |
| Reset | One `0x09` RWDT reset between arm and recovery, ROM saved PC `0x4ff013bc` |
| Retained sample | Request `0x42525034`, phase `0x50344f4b`, check word `0xf6c872c8` verified |
| Recorder | Fingerprint `0xe4af71ab` at arm and after reset |
| Recovery | Original factory, Linux and partition table digests matched, restored UART shell reported `6.18.0-p4linux-debug+` |

The first invocation stopped before writing flash because the
board identification log path was wrong. The retry used the
identity log from the recovery archive and executed the same
candidate. Build, layout and UART evidence are archived in
`backups/phase5-ipc-lp-observer.FeFlQw/`.

The qualification covers an intentional SRAM loop with interrupts
masked on CPU0. The LP sample provides PC and SP. CPU0 privilege
and behaviour during the native Linux IPC stall remain unverified.
