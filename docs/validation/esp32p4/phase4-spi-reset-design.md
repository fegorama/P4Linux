# Phase 4 SPI failure recovery and RWDT reset-domain review

| Field | Value |
| --- | --- |
| Date and scope | 2026-12-10, CPU0 and ESP32-P4 silicon v1.3. Static review of ESP-IDF 5.5.1, the DEBUG96 ELF and historical UART evidence. |
| Related decisions | [ADR-0010 diagnostic RWDT](../../decisions/ADR-0010-rwdt-diagnostic-reset.md), [ADR-0016 watchdog proposal](../../decisions/ADR-0016-production-watchdog.md). |
| Status | **PASS** for static identification of the archived RWDT request and ROM call. **BLOCKED** for a recoverable SPI timeout. Proposed cache-suspended reset diagnostic and a real stuck-command reset are **NOT TESTED**. |

## Reset attribution and limits

The v1.3 datasheet distinguishes HP core reset, which covers HP CPUs
and peripherals, from system reset, which also covers the LP system.
It lists RWDT timeout actions and identifies `LP_DYN_SLOW_CLK` as its
clock. The generic ESP-IDF HAL stage action
`WDT_STAGE_ACTION_RESET_SYSTEM` is a programming interface name.
For the archived DEBUG96 experiment, the specific hardware evidence is
ROM cause `0x9`, described by ESP-IDF's ESP32-P4 ROM header as an HP
system reset from the LP watchdog. That header also maps it to
`RESET_REASON_CORE_RWDT`. The repeated physical runs observed preserved
LP RAM and successful flash boot after that reset. Their reset command
was armed from normal diagnostic execution, outside the SPI NOOS guard.
[Datasheet reset domains](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_datasheet_en.pdf#page=45) ·
[Datasheet watchdog](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_datasheet_en.pdf#page=48) ·
[Ordinary reset evidence](debug96-rwdt-repeat.md)

The SDK's ESP32-P4 reset header identifies separate MSPI AXI and APB
reset request and force-no-reset fields. Their descriptions in the
checked-out register header are reserved. Neither those field names nor
the ROM reset cause establish which MSPI state machines, cache request
paths or external flash state were cleared. The SDK's
`spimem_flash_ll_sync_reset` toggles both SPI0 and SPI1. No reviewed
source establishes that it can safely abort an active SPI1 read and then
resume SPI0/cache operation on v1.3. Do not use an undocumented reset or
write a command register to manufacture a stuck controller. The
[clock witness](phase4-flash-clock.md) exercised cache suspension with
SPI1 idle and remains the baseline for that condition.

## RWDT programming and timing

The DEBUG96 ELF calls ROM `wdt_hal_config_stage` at `0x4fc00204`
with stage 0, 1,500,000 API ticks and action 3. It disables flash-boot
mode and stages 1–3, enables RWDT and reapplies write protection before
the wait. Espressif advisory AR2026-004 documents that v3.1 and earlier
ROM can give a watchdog timeout twice the software setting, with
software compensation in some SDK versions. The archived DEBUG96 call
passes the value unchanged to ROM. The archived host elapsed time also
includes UART output, reset and monitor startup. Use programmed
stage-hold readback and a measured LP reference to establish the
actual expiry. Do not derive a deadline from the nominal clock or the
archived host interval alone.
[Espressif advisory AR2026-004](https://documentation.espressif.com/AR2026-004_Compatibility_Advisory_for_ESP32-P4_Chip_Revision_v3.2_EN.pdf) ·
[DEBUG96 reset timing record](debug96-rwdt-repeat.md)

## Candidate diagnostic and acceptance

Use a default-off diagnostic profile with explicit UART arming after
the autonomous flash baseline passes. Require one arm per operator
command and return to an unarmed UART prompt on reboot. Keep the
existing hardware configuration for normal loads. Start with SPI1 idle.
Before suspending the cache, capture the ROM reset cause, the RWDT clock
selection, effective stage hold and the pre-reset flash CRC. Arm stage 0
using the previously exercised RWDT action and verify the resulting
configuration. Enter the real NOOS guard and model the stalled software
wait entirely in IRAM with a verified stack and data in internal RAM.
The wait must have no flash dereference, no scheduler dependency and
no re-enable of the external cache. Use a host timeout and a hardware
recovery route independent of the test code.

Acceptance requires exactly one new ROM cause `0x9`, successful flash
boot to the disarmed prompt, an unchanged factory CRC, and passage of
FLASH-01 through FLASH-06 after reboot. Measure expiry with an identified
clock and define the allowed range before testing. On a missing or wrong
reset, stop sending commands, preserve UART evidence, and use the physical
reset/BOOT controls to enter ROM download mode and restore the verified
factory backup if needed. No reset prerequisite depends on an automatic
boot-time rearm. Authorization to flash a diagnostic artifact is separate
from approval of the design.

This would qualify a cache-suspended software stall with idle SPI1. A
later controlled real-transaction failure needs its own safe setup,
timeout criteria and reset-domain evidence. The test does not authorize
a production watchdog policy or establish that a stuck SPI1 transaction
is cleared by RWDT.

## Single-shot diagnostic implementation

The default-off `P4_FLASH_RWDT_TEST` option requires the autonomous
`P4_FLASH_CLOCK_TEST` profile. The implementation opens a bounded UART
window after FLASH-01 through FLASH-06. Only `r` initiates the reset
sequence. It configures and write-protects RWDT while the cache is
available, checks the stage actions and reads back the programmed hold
and LP slow-clock selection using `soc/lp_wdt_reg.h` and
`soc/lp_clkrst_reg.h` from ESP-IDF 5.5.1. It then verifies SPI1 is idle,
enters the existing NOOS guard and enables RWDT in IRAM. After enabling,
execution remains in the IRAM wait loop until reset. The same application
boots back into the disarmed prompt, which times out into the remainder
of the autonomous tests. This uses the tested 1,500,000 API tick request.
It does not assume the hardware hold equals the API argument.

From the project root, activate ESP-IDF v5.5.1, copy the existing autonomous
`sdkconfig` to an isolated build directory and use:

```bash
idf.py -C bootloader/esp32p4 -B "$run/build" -D "SDKCONFIG=$run/sdkconfig" \
    -D P4_FLASH_CLOCK_TEST=ON -D P4_FLASH_RWDT_TEST=ON -D P4_LINUX_BOOT=OFF \
    -D P4_RETENTION_TEST=OFF -D P4_FLIGHT_RECORDER_TEST=OFF build
```

Local `backups/phase4-flash-rwdt.YpVlJI/` contains the candidate build
commands, ELF inspection, checksum manifest and the prepared bench harness.
The harness reads serial at 115200 baud, allows up to 35 seconds from
sending its single `r` to the post-reset prompt, and checks ROM cause,
factory CRC and the terminal BSP marker. That interval includes startup
and is a host acceptance bound, not a measured watchdog expiry. The
bench procedure uses the previous clock witness's factory-only backup,
write and restore process after verifying current board identity and
partition contents. A real SPI transaction remains outside this diagnostic.

## Physical single-shot run on 2026-12-10

**FAIL for single-reset acceptance.** The owner authorized the temporary
factory-only flash and restoration. The current partition table and full
factory backup matched the earlier clock-witness backups before writing.
The flashed candidate BIN SHA-256 is
`6581e73805c6fed6220f17cb0d31116cbd6142caa4b93e728dd2a4e882c4478b`.

| Check | Observation | Result |
| --- | --- | --- |
| Clean build | ESP-IDF completed the clean build and partition size checks without compiler/linker warnings. ELF identity and load segment layout match the flashed relink. Differences in allocated sections are confined to `.flash.appdesc`. | PASS |
| Candidate relink and static checks | Compiled against the DEBUG28 reference configuration, linked and produced a 247,232-byte valid ESP32-P4 image. The wait and loop are in IRAM. After entering the guard the routine calls only the ROM watchdog helpers before its wait loop. The disassembly places the wait branch at `0x4ff05786`. | PASS |
| Local regressions | Updated flash objects with neither option enabled and with only the clock witness enabled matched the corresponding reference objects after debug stripping. The strict ABI and all 12 recorder core tests passed. | PASS |
| Armed watchdog and first ROM reset | One arming marker. Requested hold 1,500,000, register readback 1,500,000 and LP slow selector 0. ROM reported `0x9` and saved PC `0x4ff05786`, matching the IRAM wait loop. | PASS for first-reset attribution |
| Single reboot to a disarmed BSP prompt | After `0x9`, the SDK printed `SPI SRAM memory test OK`. ROM then reported surprising cause `0x10 (CHIP_LP_WDT_RESET)` before any BSP banner or second arming marker. The harness rejected the two-cause sequence. | FAIL |
| Regression after the second reboot | Cache-guard clock test, flash CRC `0xfab0dd35`, FLASH-01 through FLASH-06 and the autonomous terminal `[TEST] SUCCESS` were observed. The final prompt received no new command. | PASS for the observed second boot |
| Restoration | Restored the original full 1 MiB factory partition, verified its digest against the backup and observed DEBUG96's monitor and FR01-HW PASS. The monitor reported an invalid ring header after POWERON. The ring was not initialized. | PASS for firmware restoration |
| Actual stuck SPI command and QEMU | SPI1 was idle during the diagnostic. No emulator run. | NOT TESTED |

The raw candidate UART SHA-256 is
`919a6065ec892e5d00d351856a2f2b5767f738170dbb65c2969cb45ea123e7da`.
The key observations are at lines 95–99, 151–154, 206–207 and 703.
The exact hardware expiry time remains unmeasured. The run, candidate and recovery manifests verified.

### Second-reset investigation

The interval affected is after the SDK PSRAM test and before the BSP
disables its inherited RWDT. The ESP-IDF bootloader configures stage 0
with the separate `WDT_STAGE_ACTION_RESET_RTC` action. The SDK
`esp_clk_init` path also feeds and reprograms that action when
`CONFIG_BOOTLOADER_WDT_ENABLE` is active. The CPU0 startup source
places the PSRAM test before `esp_clk_init` and before BSP dispatch.
This makes the boot watchdog a candidate for the second reset. The UART
capture contains neither a second saved PC nor a watchdog register
snapshot at that boundary, so the exact arming site and expiry mechanism
remain unverified. In particular, the two distinct ROM reset reasons do
not establish that the diagnostic armed twice.

Stop progression to a SPI timeout policy while the second reset is
unexplained. The next comparison needs time-stamped milestones before
and after SDK PSRAM testing and clock setup, together with RWDT enable,
action, hold and counter readbacks where the hardware permits. Keep the
same diagnostic and restoration path to isolate the startup behavior.
The existing bootloader and watchdog settings were preserved in this run.
