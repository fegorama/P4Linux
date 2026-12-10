# DEBUG96 Timer Group 0 APB recovery

| Field | Value |
| --- | --- |
| Date and target | 2026-12-10, ESP32-P4 v1.3, CPU0. |
| Baseline | [DEBUG96 double-reset investigation](debug96-double-reset-investigation.md#physical-run). |
| Source and toolchain | P4Linux `759024a` plus local changes. ESP-IDF v5.5.1, Espressif GCC 14.2.0 and GNU Binutils 2.43.1. |
| Evidence | `backups/debug96-rwdt-apb-recovery.zCl8Kg/` and its `integration/` directory. |

## Correction and acceptance

The cache-guard diagnostic's trace wrapper temporarily enables the Timer
Group 0 APB clock during `esp_clk_init` if CPU0 reports an HP-system
RWDT reset and the gate is closed. It restores the prior gate state
before peripheral initialization. It uses the SDK's Timer Group LL clock
operation and orders the MMIO accesses with the BSP fence. CPU0 owns
clock setup at this boundary. The correction leaves the RWDT
configuration, calibration algorithm and SYSTIMER untouched.

`P4_FLASH_RWDT_APB_RECOVERY` is default-off and requires the existing
`P4_FLASH_RWDT_BOOT_TRACE` diagnostic profile. This preserves the
unmodified reproduction path and confines the corrective action to the
qualified profile. Enabling the APB gate is the only corrective register
write. No reset control or calibration clock selector is changed by the
wrapper. No production boot, watchdog or clock policy is qualified here.

Acceptance requires an open-gate readback after intervention in the
instrumented run, calibration return, exactly one ROM reset (0x09)
after one arming command, return to the disarmed prompt, a matching
factory CRC, and `[TEST] SUCCESS`. Restore and verify the full 1 MiB
factory partition and DEBUG96 command loop on exit.

## Build and procedure

Activate the pinned ESP-IDF environment, copy the archived autonomous
`sdkconfig` to an isolated build directory and use this profile:

```bash
idf.py -C bootloader/esp32p4 -B "$run/integration/build" \
    -D "SDKCONFIG=$run/integration/sdkconfig" \
    -D P4_FLASH_CLOCK_TEST=ON -D P4_FLASH_RWDT_TEST=ON \
    -D P4_FLASH_RWDT_BOOT_TRACE=ON -D P4_FLASH_RWDT_APB_RECOVERY=ON \
    -D P4_LINUX_BOOT=OFF -D P4_RETENTION_TEST=OFF \
    -D P4_FLIGHT_RECORDER_TEST=OFF build
```

The board candidates were compiled and relinked against the archived
reference configuration and libraries. The instrumented image substitutes
the diagnostic Timer Group 0 calibration object. The integrated image
uses the original SDK calibration object and the repository wrapper
compiled with `P4_FLASH_RWDT_APB_RECOVERY=1`. Reproduce the respective
artifacts from the project root using `python3 "$run/relink-candidate.py"
"$run"` and `python3 "$run/integration/relink.py" "$run/integration"`.

The authorized factory-only preflight, flash and rollback use the
[existing hardware procedure](phase4-rwdt-calibration-trace.md#procedure).
Each session sends only one `r` with the UART kept open throughout the
candidate capture. The two images are tested separately.

## Observations

The instrumented boot traced `HP_SYS_CLKRST_SOC_CLK_CTRL2_REG` before
and after SDK peripheral initialization. The first boot changed its
Timer Group 0 APB gate from 1 to 0. After the HP-system reset (0x09), the
register still read `0x208000be` with the gate closed. The TGRT clock
enable was 1 and the Timer Group 0 reset-enable bit was 0 throughout.
The corrective write changed the APB register to `0x20a000be`. The
calibration then showed START and RDY set at poll entry, with timeout
clear, and returned 3,748,429. On return the wrapper restored
`0x208000be`. The next prompt arrived 23.471 s after the host sent
`r`.

This establishes retained Timer Group 0 APB gating as the cause of the
zero calibration readbacks in the preceding failing profile. Temporarily
opening the gate is sufficient for the observed 0x09 startup path. The
instrumented candidate reported one 0x09, matched the host factory CRC
`0xd1364795` before and after the reset, and completed the autonomous
suite. Factory restoration passed, including digest verification and
return to the DEBUG96 monitor with FR01-HW PASS.

The candidate BIN digest is
`a253fb1dd789e6af8994d6b33ec4c6d94bbe33c86b418e1891b4f3890813cee7`.
The physical and local evidence manifests verified. The Flight Recorder
host ABI and 12 core tests passed. With recovery disabled the trace
object matches the archived trace object after debug stripping.

The integrated image used the original SDK calibration code. It recorded
one 0x09 after one `r`. The first calibration attempt after 0x09 returned
3,745,946. The disarmed prompt arrived at approximately 23.34 s on the
host. Both factory CRCs were `0x13a15c7c`, matching the host CRC of the
candidate's first 4,096 bytes. The cache guard checks and full autonomous
suite passed. Its BIN SHA-256 is
`e2cea72149a427983e43894fdc24342e2cede8dd8ac198ad677183dd67c9c30c`.

ESP-IDF CMake generated the recovery-enabled compile command. It passed
with `-Werror` and produced the same trace object as the reference relink
after stripping debug data. A full clean rebuild of the entire SDK and
QEMU execution were not performed. The physical result applies to the
reference relinks and the scoped on-board workload.

Both physical runs passed full factory restoration. The integrated run
returned to the DEBUG96 monitor with FR01-HW PASS. The ROM reported
POWERON and the recorder reported an invalid header. Neither restoration
issued a format command. The specific cause of the header invalidation
remains inconclusive. The archived recorder retention results retain
their original scope.

**PASS** for the corrected single-trigger workload in both physical
runs, including the repository option linked against the original SDK.
The historical double-reset FAIL remains the uncorrected baseline.
**NOT TESTED** for a clean whole-SDK build, QEMU, independent CHIP_PU
measurement and sustained repetitions of the corrected run.
