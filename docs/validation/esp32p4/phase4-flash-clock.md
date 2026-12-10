# Validation record — SYSTIMER under the SPI flash NOOS cache guard

| Field | Value |
| --- | --- |
| Date and scope | 2026-12-10, Phase 4 autonomous diagnostic profile, ESP32-P4 silicon v1.3, CPU0. |
| Requirement | Verify that SYSTIMER advances while the default flash NOOS guard suspends the external-memory cache. Preserve the [DEBUG28 hardware regressions](phase4-bsp-baseline.md) and [SYSTIMER baseline](../../decisions/ADR-0005-systimer-baseline.md). |
| Source and toolchain | P4Linux `759024af52ada4415d5e0a374c7ad2be46afc12b` plus local sources. ESP-IDF v5.5.1 `fcae32885b0296b32044cb99ecbdc50d98dddb83`, Espressif GCC 14.2.0, GNU Binutils 2.43.1 and esptool 4.14.0. |
| Evidence | Local `backups/phase4-flash-clock.5PUwFC/`, including build outputs, ELF inspection, serial captures, board commands and recovery artifacts. |

## Objective and limits

The default-off `P4_FLASH_CLOCK_TEST` option adds a clock witness to the
autonomous BSP diagnostics. It initializes the existing SYSTIMER profile
with machine interrupts masked. After verifying the SPI1 command register
is idle, it invokes the flash driver's real NOOS guard. Inside the guard
it checks the HAL's external instruction/data cache suspension state and
takes two bounded UNIT0 snapshots. The lower word is sufficient for the
unsigned delta between adjacent samples. The test passes for a nonzero
delta below one nominal second. This threshold concerns the witness and
sets no SPI transaction deadline.

The SPI1 command check uses ESP-IDF v5.5.1's
`SPI1_MEM_C_CMD_REG` in
`components/soc/esp32p4/register/soc/spi1_mem_c_reg.h`.
The SDK HAL's command-completion test uses the same full-register
zero comparison. The witness reads this register with SPI1 idle and
issues no SPI command while holding the cache guard. The cache-enabled
query on P4 reports software state maintained by the HAL. The witness
returns through the NOOS resume callback before printing or running the
ordinary flash tests. [ESP-IDF v5.5 SPI0/1 concurrency documentation](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32p4/api-reference/peripherals/spi_flash/spi_flash_concurrency.html)

## Procedure

From the repository root, copy the existing autonomous `sdkconfig`
into a private build directory and activate ESP-IDF v5.5.1. Build with:

```bash
idf.py -C bootloader/esp32p4 -B "$run/build" -D "SDKCONFIG=$run/sdkconfig" \
    -D P4_FLASH_CLOCK_TEST=ON -D P4_LINUX_BOOT=OFF -D P4_RETENTION_TEST=OFF \
    -D P4_FLIGHT_RECORDER_TEST=OFF build
```

The board candidate was independently formed with the archived DEBUG28
compile and link settings. The evidence directory contains
`relink-candidate.py`, which rebuilds the flash object with
`-DP4_FLASH_CLOCK_TEST=1`, relinks the freshly compiled application
objects under the reference libraries and produces the image with the
archived Ninja conversion command. Rebuilding with the option omitted
and relinking reproduced the reference ELF identity, allocated sections
and load segments.

With owner authorization, read the partition table at `0x8000` and the
full 1 MiB factory application at `0x10000` via esptool using
`/dev/ttyACM0`. Verify the board identity, recovery hashes, table
identity, installed DEBUG96 prefix, candidate image checksum and size
before writing. The archived `board.sh` writes only the factory offset
with flash mode, frequency and size preserved. Its exit handler restores
the full factory backup even if the candidate test fails, verifies the
restored bytes and checks the DEBUG96 monitor banner. The accompanying
`capture.py` opens exclusive UART at 115200 baud, boots via RTS and
validates terminal markers from the capture.

## Results

| Check | Observation | Result |
| --- | --- | --- |
| Clean build | ESP-IDF completed all 1,052 application build steps and partition size verification. The build log contained no compiler or linker warnings. The image is 246,736 bytes and fits the 1 MiB factory partition. | PASS |
| Static and default-profile regression | All 15 debug-stripped application objects matched DEBUG28 with the option omitted. The candidate verifier located the witness and HAL state helpers in IRAM and the NOOS table in DRAM. The clean and independently relinked probe ELFs had matching ELF identity and segment layout, with seven differing bytes limited to `.flash.appdesc` among allocated sections. | PASS |
| Host recorder regression | Strict C11 ABI and all 12 core tests passed. | PASS |
| Board clock witness | `[FLASH-CLOCK] Cache guard: PASS, delta=6 ticks`. The two UNIT0 samples advanced while the HAL reported both external cache types suspended. | PASS |
| Board autonomous regression | FLASH-01 through FLASH-06 passed. The reported first 4 KiB factory CRC32, `0xfe89377e`, matched the flashed image. PSRAM, traps, CLIC, timer, atomic and PMP/U-mode tests reached the terminal `[TEST] SUCCESS` marker. Rearm recorded 1,000 rounds, 10,000 IRQs and zero failures. | PASS |
| Factory restoration | The image was written only at the verified factory offset. After the test, esptool verified the entire restored 1 MiB against the pre-test backup. The DEBUG96 monitor reached its command loop and yielded FR01-HW PASS. The restored monitor reported an invalid ring header after POWERON. The drill did not format the ring. | PASS for firmware restoration |
| Stuck-command recovery implementation | ESP-IDF's local implementation describes `spimem_flash_ll_sync_reset` as a whole memory-SPI reset and toggles both SPI0 and SPI1. A verified sequence for forced quiescence and safe reuse of the flash/cache path is unavailable. The current poll callback also cannot return an error. | BLOCKED |
| Forced fault on hardware and QEMU | No stuck command was induced. No QEMU run was performed. | NOT TESTED |

The flashed candidate BIN SHA-256 is
`6f2ec488475d3dce098f5380989a649e473d6ee0f2c6c64282c78870488c59d6`.
The physical UART SHA-256 is
`946738decbfe7237ca865d9a650001df66c214adb02970135d1f33984a6dae8c`.
The archived run manifest, candidate and recovery hashes verified.

Two early relink orchestration attempts failed before image creation, first
because the baseline objects were still being produced, then because the
generated binary was not a named Ninja target. The successful relink used the
completed object set and the conversion command extracted from the default
Ninja graph.

The clock result qualifies progress during an idle-controller cache guard
on the tested profile. Deadline accuracy, operation with SPI1 stuck and
controller recovery after a forced timeout remain open. No watchdog policy,
flash transaction behavior or architectural decision changed.
