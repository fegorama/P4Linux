# DEBUG96 double-reset investigation

The DEBUG96 single-trigger criterion is **FAIL**. Keep the existing scoped
Flight Recorder retention, CSR, cycle, BSP and factory restoration PASS
records. The failing workload used the autonomous cache-guard image with
Flight Recorder and retention both disabled. It establishes a BSP startup
failure, while the separate recorder-only runs establish their scoped
retention results. DEBUG97 and subsystem consolidation remain on hold.

## Evidence and competing explanations

The [calibration trace](phase4-rwdt-calibration-trace.md#physical-observations)
recorded one `r`, ROM cause 0x9 and a saved PC in the IRAM wait loop.
The RWDT was enabled at PSRAM and clock entry with stage 0 action 3 and
hold 1,500,000. After SDK reconfiguration it was still enabled, with
action 4 and hold 217,600. The next boot marker after the first
`cal-in` was ROM cause 0x10. Both other boots returned a nonzero first
calibration result. The gap from `cal-in` to 0x10 was 3.102 s as observed
by the host. This includes transmission and buffering. The factory CRC
matched and the final diagnostic suite completed. The run and recovery
manifests were reverified without opening the board.

The leading explanation is expiry of the already-enabled RWDT in its new
stage-0 configuration while startup is inside or near the first
calibration call. The calibration stall mechanism remains open. A
calibration that reaches polling with neither ready nor timeout asserted,
a stall before the polling loop, and a return unobserved by UART remain
distinguishable possibilities. The SDK retries on zero, but this capture
contains no zero result or second attempt on that boot. Espressif's
v3.2 compatibility advisory describes a ROM watchdog timeout scaling
issue on v3.1 and earlier. It is consistent with the interval, but cannot
identify the calibration fault or measure the hardware expiry from UART.
[Espressif advisory](https://documentation.espressif.com/AR2026-004_Compatibility_Advisory_for_ESP32-P4_Chip_Revision_v3.2_EN.html)

The serial harness opened one exclusive handle, set DTR and RTS false,
pulsed RTS once at the beginning, then wrote only one byte. There was no
software reopen or line-control operation between the two ROM causes.
Earlier DEBUG96 evidence shows a POWERON around a serial reopen even
without an explicit RTS pulse. Driver or electrical effects remain
unmeasured. The recorded 0x10 and active action 4 favor RWDT over an
external reset. A passive UART capture with `CHIP_PU` observation would
test the electrical alternative independently.

The failing boot never reached the BSP watchdog disable or a command
loop. The recorder profile calls `fr_dump` on entry. The explicit
`w` and `i` commands can arm after validation. Persistent bytes cannot
dispatch those commands, and the recorder was excluded from the failing
image. After verified image restoration, the separate boot reported
POWERON and an invalid header. Restoring flash restores code, while the
ring occupies an LP RAM NOINIT region. Loss of ring validity across a
whole-chip reset or POWERON is plausible and previously observed around
serial reopen. There is no raw header or fingerprint at the intervening
boundaries. Classification is **INCONCLUSIVE** for the exact transition
that invalidated the header. Independent corruption remains unproven.
Do not format the current ring during investigation.
[Reference rerun](debug96-reference-rerun.md)

## Reset paths in the reviewed startup and diagnostics

| Path | Behavior and relevance |
| --- | --- |
| ROM and ESP-IDF bootloader `bootloader_config_wdt` in `bootloader_support/src/bootloader_init.c` | SPI boot uses RWDT and MWDT0 flash-boot protection. The SDK routine removes RWDT flash-boot mode, optionally initializes and enables stage 0 with RESET_RTC, then removes MWDT0 flash-boot mode. An application SDK config and an application readback do not establish which options are in the resident second-stage bootloader. Establish its provenance before attributing the state to it or to retained hardware. |
| BSP `flash_rwdt_test` / `flash_rwdt_wait` in `bsp/esp32p4/src/p4_flash.c` | The single `r` disables RWDT and flash-boot mode, configures stage 0 RESET_SYSTEM and stages 1–3 OFF, verifies readbacks, enters the cache guard, enables RWDT and waits in IRAM. No further feed or arming occurs in this loop. |
| SDK `esp_clk_init`, `select_rtc_slow_clk` in `esp_system/port/soc/esp32p4/clk.c` | Unlocks, feeds, programs the temporary stage-0 RESET_RTC, and relocks. It repeats feed and programming with the normal boot timeout only after slow-clock selection returns. The captured CFG0 leaves stages 1–3 OFF on the failing boot. |
| SDK `rtc_clk_cal` / `rtc_clk_cal_internal` in `esp_hw_support/port/esp32p4/rtc_time.c` | Handles any previous cycling operation, configures the clock, writes START, delays, polls ready and timeout, and clears START on return. A calibration timeout returns zero to the selector. The calibration timeout flag and MWDT0 are separate functions of Timer Group 0. No in-call status or polling PC was captured. |
| SDK `cpu_start.c`, bootloader error paths and panic machinery | CPU startup has error paths that call `abort`. Bootloader load failures can call `bootloader_reset`. Panic can arm RESET_RTC as a fallback and call `panic_restart`. The capture shows continued PSRAM and clock startup, with no reported panic or load failure. The application links ROM watchdog HAL entry points. SDK HAL source alone does not establish ROM timing. |
| `start_cpu0` / `loader_disable_watchdog` in `bootloader/esp32p4/main/loader.c` | Disables inherited RWDT by unlocking, disabling and relocking before dispatching to the BSP diagnostics. This point is after SDK clock initialization and was absent after 0x9. The autonomous path does not start the scheduler. SDK IWDT/TWDT startup routines are not evidence of live MWDT state at calibration. |
| Other BSP profiles and hardware sources | `fr_watchdog_reset` in `p4_flight_recorder.c` and `retention_watchdog_reset`, `esp_restart_noos` and `esp_rom_software_reset_cpu` in `p4_retention.c` are outside the failing profile. MWDT0/1, SWD, brownout, glitch, lockup, USB/JTAG and external reset are alternative hardware sources. Their enable and latched status were not sampled during the failure. |

## Hardware registers

| SDK symbols | Interpretation and evidence |
| --- | --- |
| `LP_CLKRST_RESET_CAUSE_REG` | Capture the full word and decode HPCORE0, HPCORE1 and LPCORE separately with the pinned SDK masks. CPU0 0x09 identifies an HP-system reset from RWDT. CPU0 0x10 identifies a chip reset from RWDT. The LP field has a separate encoding. Capture early and record whether a prior stage may have cleared the latches. Existing observations are ROM output, not raw register reads. |
| `LP_WDT_CONFIG0_REG`, `LP_WDT_CONFIG1_REG`, `LP_WDT_CONFIG2_REG` through `LP_WDT_CONFIG4_REG` | Enable, flash-boot mode, stage actions and programmed holds. SDK stage codes are 0 OFF, 1 interrupt, 2 CPU reset, 3 HP-system reset, 4 chip reset. CONFIG1 is a programmed hold, not a live countdown. Feed and write-protection operations are traced through source, with no diagnostic writes to their registers. |
| `TIMG_RTCCALICFG_REG(0)`, `TIMG_RTCCALICFG1_REG(0)`, `TIMG_RTCCALICFG2_REG(0)` | Observe START, RDY, count value and TIMEOUT. In the pinned SDK RDY is bit 15 of RTCCALICFG and TIMEOUT bit 0 of RTCCALICFG2. Sample before cleanup, with START and the threshold alongside them. No physical flag values are available. |
| `HP_SYS_CLKRST_PERI_CLK_CTRL21_REG`, `LP_CLKRST_LP_CLK_CONF_REG`, `TIMG_WDTCONFIG0_REG(0/1)` | Record calibration clock enable, source and divider, LP slow mux, and MWDT enable and flash-boot action state. Check documented clock accessibility before any MWDT read and mark unavailable rather than enabling a gated clock. |

Cross-check the register map and reset domains against the Reset and
Clock, TIMG and WDT chapters of the ESP32-P4 TRM and the v1.3 datasheet.
The directly accessible official TRM index is preliminary. The detailed
reset table and register description were cross-checked from a hosted
copy of Espressif's preliminary TRM against the pinned SDK. Names and
field widths can differ between revisions. The exact calibration
ready/timeout field positions above come from the pinned SDK headers.
Before instrumentation, confirm these against the applicable TRM register
tables and record any discrepancy instead of borrowing another SoC's map.
[Espressif TRM index](https://www.espressif.com/sites/default/files/documentation/esp32-p4_technical_reference_manual_en.pdf#page=13) ·
[Preliminary reset table](https://www.taterli.com/wp-content/uploads/2025/03/esp32-p4_technical_reference_manual_en.pdf#page=446) ·
[Preliminary reset register](https://www.taterli.com/wp-content/uploads/2025/03/esp32-p4_technical_reference_manual_en.pdf#page=555) ·
[v1.3 datasheet](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_datasheet_en.pdf#page=48)

## Proposed diagnostic and acceptance

1. Preserve and checksum the existing evidence and keep the factory image
   untouched for the passive tests. Inspect the UART and reset wiring.
   Capture with passive RX, independent trigger TX without modem-control
   connections, and observe `CHIP_PU` and supply if available. Compare
   an idle control session with the single-trigger run.
2. With separate authorization, prepare a default-off diagnostic build.
   Capture raw reset-cause words at the earliest safe boot boundary before
   causes can be cleared, and at the first application boundary. If the
   resident bootloader prevents early capture, keep the bootloader
   untouched and report that evidence limit. Capture RWDT stage state and
   safely readable MWDT/flash-boot and SWD state. Match PC evidence to the
   ELF and compare both ROM labels to raw fields. Do not clear cause flags.
3. Propose a local SDK diagnostic variant of `rtc_clk_cal_internal`
   with bounded snapshots at entry, before/after any old-cycling wait,
   after START, before polling and after observing ready/timeout.
   Add a bounded late-poll checkpoint if both flags remain clear. Preserve
   existing ordering, watchdog feeding, calibration parameters and clock
   setup. Avoid UART inside the tight poll. A compact trace in a separate
   verified scratch area may be used only after proving reset retention
   and non-overlap with the recorder. Otherwise use bounded external
   trace markers and readouts. Missing observations across a chip reset
   remain inconclusive if the observation channel lacks retention.
4. Sample the raw recorder header read-only before and after each
   separately controlled reset or restore boundary where practical. Record
   the exact validation failure, cause and digest. Distinguish invalid
   input, expected loss across the LP reset domain and corruption on a
   documented retaining path. Keep formatting outside this procedure.
5. For any separately authorized flash run, verify the board, partition
   table and complete factory backup before writing only the factory app.
   Restore the original partition on every exit and verify the full
   digest and DEBUG96 command loop. Preserve raw capture and timestamps.

Risks include timing perturbation, loss of trace bytes or LP data on a
chip reset, destructive reads on unverified registers, and misleading
debugger behavior if a halt stops watchdogs. Use read-only, bounded
instrumentation and compare an instrumented result against the existing
reference. Keep calibration, SYSTIMER, flash layout and watchdog policy
unchanged throughout the diagnostic.

Diagnostic acceptance requires one logged trigger, independently
accounted reset-line behavior, raw causes distinguishing both resets,
and reaching a checkpoint that distinguishes a pre-START stall, a
polling stall, a timeout and a successful return. A missing checkpoint
alone is insufficient to identify an instruction. Recorder attribution
requires paired read-only snapshots and reset-domain evidence. The
single-reset gate stays FAIL until a separately approved correction is
physically validated with exactly one 0x9, a disarmed prompt, a matching
factory CRC and passing BSP and scoped recorder regressions.

This investigation used archived hardware data and static inspection.
New raw cause sampling, calibration flag sampling and electrical controls
are **NOT TESTED**. No functional code, factory contents or recorder
contents were changed. Instrumentation and correction require owner
authorization.

## Authorized diagnostic build

The local archive `backups/debug96-rwdt-root-cause.nTYqmj/` contains a
diagnostic-only copy of the BSP trace and ESP-IDF v5.5.1 calibration
translation unit. From the project root, run
`python3 "$run/relink-candidate.py" "$run"` with `run` set to the absolute
archive path. The script re-creates the calibration copy from the pinned SDK,
checks each insertion site, recompiles against the DEBUG28 reference
configuration, and substitutes a single member in a copy of the SDK
archive. The regular SDK checkout and default build rules are unchanged.

The candidate captures the raw reset-cause register at PSRAM and clock
entry. These application samples follow ROM and bootloader execution,
which could already have changed flags. During the first startup
calibration attempt only, it records raw Timer Group 0 calibration and
clock configuration at entry, at the pre-existing cycling wait boundary,
before and after START, before polling and after observing ready or
timeout. No sample is taken in either tight poll. The additional UART
prints can affect the observation, so compare against the earlier
boundary trace. No independent electrical probe or early bootloader
trace is available in this setup. Raw MWDT/SWD state is outside this
candidate because safe startup access has not been established.

| Check | Result | Evidence |
| --- | --- | --- |
| Diagnostic compile, reference relink and image validation | PASS | `relink.log`, `elf-inspection.log`, `image-info.log` |
| Linked calibration path | PASS. Eight checkpoint call sites target the IRAM trace callback. The generated calibration source changes only by inserting the calls. | `rtc_time.c`, `candidate.dis`, `call-sites.log` |
| Host Flight Recorder regression | PASS. Strict ABI and all 12 core tests passed. | `host-tests.log` |
| Physical boot and Timer Group 0 capture | PASS for diagnostic capture. After explicit owner authorization, one command reproduced 0x9 then 0x10. Both raw causes and the zero calibration readbacks were captured. | `candidate-uart.log`, `trace-summary.log` |
| Single reset | FAIL. One command produced two physical resets. | `candidate-uart.log`, `candidate-timing.jsonl` |
| QEMU and independent electrical control | NOT TESTED | — |

## Physical run

The preflight identified ESP32-P4 v1.3 and matched the full factory
backup and the partition table against the prior run before writing only
the application at `0x10000`. The candidate BIN SHA-256 was
`4f244afbdcaaeedbffd88d4e73294dcc40f66edec56f6c2edb80e20ed5b516da`.

| ROM cause | Raw reset-cause word at PSRAM and clock entry | CPU0 / CPU1 / LP cause | Timer Group 0 calibration |
| --- | --- | --- | --- |
| 0x01 | `0x021060c1` | 0x01 / 0x01 / 0x01 | START read back as 1, RDY was 1 at poll entry, calibration returned. |
| 0x09 | `0x021264c1` | 0x09 / 0x09 / 0x01 | All three calibration words read zero at entry, before START, after START and at poll entry. No prior cycling wait was entered. No RDY, timeout or return marker preceded the next reset. |
| 0x10 | `0x02142850` | 0x10 / 0x10 / 0x10 | START read back as 1, RDY was 1 at poll entry, calibration returned. |

The CPU0 saved PC after 0x09 was `0x4ff05788` in the candidate's IRAM
wait loop. At application entry after 0x09, RWDT was enabled with
CFG0 `0xb007ee00` and hold 1,500,000. After SDK stage-0 configuration
it was still enabled, with CFG0 `0xc007ee00` and hold 217,600.
After the trigger, 0x09 arrived at 21.476 s, the failed poll-entry
marker at 23.258 s and 0x10 at 26.319 s. These are host observations.

The calibration routine reached the second polling interval after
issuing START. The CPU reads show no reflected START, threshold,
cycle count or result in Timer Group 0 after 0x09. This narrows the
failure beyond a calibration timeout. The leading root-cause hypothesis
is that the Timer Group 0 APB gate remains closed across the HP-only
reset. The pinned SDK's `esp_perip_clk_init` gates that bus on the
initial POWERON path, after calibration. Its source states that
HP_SYS_CLKRST retains state through HP core resets. Startup calls
`esp_clk_init` before `esp_perip_clk_init`, and the calibration routine
does not enable the Timer Group 0 APB bus. The all-zero readbacks are
also compatible with reset holding the block or another bus-access
condition. The actual gate and peripheral reset bits were not captured.

The next discriminating capture should sample
`HP_SYS_CLKRST_SOC_CLK_CTRL2_REG` (Timer Group 0 APB gate),
`HP_SYS_CLKRST_PERI_CLK_CTRL20_REG` (TGRT clock enable),
`HP_SYS_CLKRST_HP_RST_EN1_REG` and
`HP_SYS_CLKRST_HP_FORCE_NORST0_REG` on POWERON before and after the
peripheral clock initializer, immediately before arming, after 0x09
before calibration and after 0x10. This candidate already samples the
selector and divider in `PERI_CLK_CTRL21`; it does not sample the
APB gate or calibration clock enable. Confirm or reject the retained
gate hypothesis before selecting a correction.

The post-0x10 cache-guard clock check and autonomous BSP suite passed.
Both factory CRCs were `0x7b3846a0`, matching the host CRC over the
first 4,096 bytes of the candidate. The original factory image was
restored and its full 1 MiB verified. DEBUG96 reached its command loop
with FR01-HW PASS. It reported POWERON and an invalid header. No format
or subsequent reset command was sent. The exact transition that
invalidated the header remains INCONCLUSIVE. The pre-existing scoped
retention PASS remains valid.

The candidate UART SHA-256 is
`c6cad6058415b967b0133c8182fb3c5a0e7e9d5992208cd8d0dea4d1f0d06c0d`.
The restored UART SHA-256 is
`f2a49d5df9a3039f5442c7afddeda5d816199c1427d5f962234f9bcc4d5409c1`.
The physical, recovery and local evidence manifests verified.

The [APB recovery follow-up](debug96-timg0-apb-recovery.md) confirms the
retained gate experimentally and records the scoped correction and its
physical regression runs. The FAIL observations above describe the
uncorrected diagnosis.
