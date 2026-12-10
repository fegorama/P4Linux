# Phase 4 RWDT startup boundary trace

| Field | Value |
| --- | --- |
| Date and scope | 2026-12-10, CPU0 and ESP32-P4 silicon v1.3. |
| Baseline | The [single-shot cache-suspended diagnostic](phase4-spi-reset-design.md#physical-single-shot-run-on-2026-12-10) observed ROM causes 0x9 and 0x10 before resuming the BSP suite. |
| Source and toolchain | P4Linux `759024af52ada4415d5e0a374c7ad2be46afc12b` plus local sources. ESP-IDF v5.5.1, Espressif GCC 14.2.0 and GNU Binutils 2.43.1. |
| Evidence | Local `backups/phase4-rwdt-boot-trace.tH4EP8/`. |

## Instrumentation and procedure

Enable the default-off `P4_FLASH_RWDT_BOOT_TRACE` only with the
previous clock and RWDT diagnostics. The linker wraps the SDK calls
to the PSRAM memory test, the CPU/RTC clock initializer and the
peripheral clock initializer. Each wrapper reports the state before
and after forwarding to the original implementation. The BSP records
one more sample immediately before its existing watchdog disable.

Each marker reports the raw low CPU cycle word, RWDT configuration 0,
stage-0 hold and LP slow-clock mux selection. The LP watchdog header
does not expose a live countdown register. The timer-hold value is a
configuration readback. The CPU cycle word orders nearby events; it
does not measure elapsed time across a clock transition or reboot.
The host records monotonic timestamps and byte offsets for reads in
the continuous UART stream, so intervals include buffering and UART
transmission. The extra ROM UART writes can perturb startup timing.

From the project root, activate the existing ESP-IDF environment, copy the
autonomous SDK configuration into the evidence directory and build:

```bash
idf.py -C bootloader/esp32p4 -B "$run/build" -D "SDKCONFIG=$run/sdkconfig" \
    -D P4_FLASH_CLOCK_TEST=ON -D P4_FLASH_RWDT_TEST=ON \
    -D P4_FLASH_RWDT_BOOT_TRACE=ON -D P4_LINUX_BOOT=OFF \
    -D P4_RETENTION_TEST=OFF -D P4_FLIGHT_RECORDER_TEST=OFF build
```

The board candidate was independently relinked with the DEBUG28 reference
libraries. The archived script rebuilds the trace and loader objects,
preserves the other objects of the last tested RWDT candidate and applies
the three linker wraps. Static inspection must verify the wraps in the
CPU0 path and the explicit BSP sample before the watchdog disable.

Reuse the previous factory-only backup and verification procedure after
owner authorization. Verify the target identity and compare the current
partition table and full 1 MiB factory backup with the previous run.
Write only the verified image at offset `0x10000`. Capture at 115200 baud
with one UART handle and send a single `r` at the first disarmed prompt.
Record every subsequent ROM cause and the last SDK boundary before each
reset. Verify the post-reset factory CRC and autonomous test marker if
the application comes back. Restore and verify DEBUG96 after success or
failure. The earlier criterion of exactly one 0x9 reset still applies.

## Physical observations

**FAIL for single-reset acceptance. PASS for locating the startup boundary.**
Only one `r` was sent. The trace reproduced `0x9` followed by `0x10`.
The SDK PSRAM test returned on the first restart. The CPU/RTC clock
initializer was entered and did not return before the second reset. There
was no peripheral clock or BSP entry marker on that boot.

| ROM cause | Boundary | RWDT CFG0 | Stage 0 hold | Decoded state |
| --- | --- | --- | ---: | --- |
| 0x1 | PSRAM in/out and clock in | `0x00012214` | 200,000 | Disabled, action 0. |
| 0x1 | Clock out through BSP entry | `0x40012214` | 1,224,000 | Disabled, action 4. |
| 0x9 | PSRAM in/out and clock in | `0xb007ee00` | 1,500,000 | Enabled, action 3, identical hold to the diagnostic. |
| 0x10 | PSRAM in/out and clock in | `0x00012214` | 200,000 | Disabled, action 0. |
| 0x10 | Clock out through BSP entry | `0x40012214` | 1,224,000 | Disabled, action 4. |

The LP slow-clock mux read zero at all checkpoints. Relative to the
host's UART write of `r`, the first reset line arrived at 21.474 s, the
last clock-entry marker at 23.186 s and the second reset line at
26.314 s. The last two markers are separated by 3.128 s at the host.
The final boot reported the same factory CRC as the initial boot
(`0x613dffdf`) and reached `[TEST] SUCCESS`.

The linked `esp_clk_init` path feeds and reprograms the already enabled
watchdog. It requests a temporary timeout based on 1,600 ms with stage-0
action 4 before the call to `select_rtc_slow_clk`. It feeds and installs
the normal boot timeout after that call returns. The short temporary
timeout, the earlier ROM advisory about watchdog timing on v1.3, and the
3.128 s host interval are consistent with expiry inside clock selection
or calibration. That is a hypothesis. The precise program counter and
watchdog action/hold immediately after the first reprogramming were not
captured. The next diagnostic should distinguish entry into slow-clock
calibration, the temporary stage-0 register readback and the calibration
return. It should preserve the original watchdog setup.

The candidate BIN SHA-256 is
`7b3acd9549894ee13009e9c3458e9581a538069cda5564b293d4dcc96824c106`.
See the archived `trace-summary.log`, `sdk-clock.dis`, serial and
timestamp data. QEMU and a hardware-stuck SPI command remain **NOT TESTED**.

The archived SDK configuration selects internal RC with 1,024 calibration
cycles. In this configuration `select_rtc_slow_clk` retries if
`rtc_clk_cal` returns zero. The ESP32-P4 implementation also polls Timer
Group 0's calibration-ready and timeout indications inside a calibration
attempt. A finer trace needs to distinguish an attempt that never exits
the polling loop from repeated attempts that exit with zero. This can
be done at the SDK call boundary first, without changing its timeout,
clock source or watchdog behavior.

The board's original factory contents were restored and verified over the
full 1 MiB. DEBUG96 reached its command loop with FR01-HW PASS. The ROM
reported POWERON and the monitor showed an invalid ring header. No format
command was sent. The physical UART SHA-256 is
`51a211891be126673c4e0eaf2ca8fbe589c464cc88d262fc861f92bdce229101`.

## Build, regression and recovery results

| Check | Observation | Result |
| --- | --- | --- |
| Clean build and independent relink | Clean ESP-IDF build completed without warnings. Both ELFs share the same identity and load segment layout. The only differing allocated section is application descriptor metadata. The 247,552-byte image fits the 1 MiB factory partition. | PASS |
| Static path checks | The three SDK paths call their wrappers. The BSP entry calls the explicit trace before disabling RWDT. An initial static attempt to wrap the BSP entry through the linker did not interpose on SDK startup dispatch. It was replaced and never flashed. The first reset's saved PC `0x4ff0578a` matches the candidate's IRAM wait loop. | PASS for linked candidate |
| Regressions | With tracing disabled the debug-stripped loader object matches the previous baseline. The strict ABI and all 12 recorder core tests passed. The boot following 0x10 completed autonomous regressions and its CRC matched the host-computed CRC of the candidate. | PASS |
| Single reset | The accepted one-arm sequence reported 0x9 and then 0x10. The next boot reached the disarmed prompt. | FAIL |
| Factory rollback | The full 1 MiB verified byte-for-byte against the pre-test backup and DEBUG96 returned to its prompt. | PASS |

The candidate, recovery and run manifests were verified. No watchdog,
ROM or SDK build policy was changed.
