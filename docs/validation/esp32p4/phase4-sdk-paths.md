# Phase 4 SDK call-path audit

| Field | Value |
| --- | --- |
| Date and scope | 2026-12-10, CPU0, archived DEBUG28 autonomous ELF and DEBUG96 reference rebuild A. |
| Objective | Classify FreeRTOS calls before and after the BSP entry and check whether any inspected path requires a scheduled task. |
| Status | **INCONCLUSIVE** for the complete scheduler-independence gate. CPU0 dispatch and the paths below are verified statically. |
| QEMU and hardware | NOT TESTED in this increment. Existing DEBUG28 and DEBUG96 physical records remain the execution baseline. |

## Method

Disassemble the ELF32 images with Espressif GNU objdump 2.43.1 using
`-d -M no-aliases`. Follow direct branch and jump targets and named resolved
`jalr` targets from both CPU0 entry points. Inspect the dispatch slot using
`objdump -s` and inspect conditional calls in disassembly. Graph edges record
possible transfers without modeling branch conditions. ROM callees, interrupt
entry and unresolved register-indirect calls require separate review. Local
`backups/phase4-sdk-paths.hKZ8DE/` contains the exact scanner, disassemblies,
path reports and SHA-256 manifests for inputs and evidence.

## Observations

| Boundary | Observation |
| --- | --- |
| SDK dispatch | `call_start_cpu0` calls `esp_psram_init` before dispatch. The dispatch loads `g_startup_fn[mhartid]`. CPU0's slot resolves to BSP `start_cpu0` in both profiles (DEBUG28 `0x4ff01b0c`, DEBUG96 `0x4ff0158e`). |
| SDK early initialization | Both graphs contain `system_early_init → esp_rtc_get_time_us → vPortEnterCritical` and `system_early_init → esp_log_timestamp → xTaskGetSchedulerState`. These are SDK bootstrap paths. |
| DEBUG28 autonomous BSP | `start_cpu0 → p4_flash_init → esp_flash_init_default_chip` reaches SDK logging in the graph. The linked logging timestamp calls `xTaskGetSchedulerState`. The graph also reaches `esp_log_impl_lock → xQueueSemaphoreTake`. Disassembly shows the semaphore call guarded by a non-null logging mutex and a scheduler-state check. Execution of that semaphore branch remains unverified. |
| DEBUG96 recorder BSP | The direct graph reaches `p4_flight_recorder_test` and contains no direct path from `start_cpu0` to the inspected FreeRTOS helper symbols. `probe_execute` still has a register-indirect transfer to review with the CSR probe and trap entry. |
| Scheduler entry | Neither direct graph found `vTaskStartScheduler`, `xPortStartScheduler` or `app_main` from the inspected roots. |

## Gate disposition

Continue with the indirect callback and trap targets, particularly DEBUG28's
flash backend, and determine whether any reachable logging or locking path
requires scheduler state after the BSP entry. The current evidence establishes
SDK helper references on the autonomous BSP path and supports separate
qualification of the diagnostic profile. The complete scheduler-independence
gate remains open.

## Indirect flash and trap follow-up

The archived DEBUG28 UART identifies the driver as `gd` and reports successful
NOOS initialization. The linked implementation of
`esp_flash_app_disable_os_functions` writes `esp_flash_noos_functions` into
the chip object's callback field at offset 8. This switch occurs after the
conditional default-chip initialization and before the BSP read tests.

| ELF location | Resolved destination and disposition |
| --- | --- |
| DEBUG28 `rom_spiflash_api_funcs` at `0x4ff15190` | Initialized pointer to `0x4ff15194`. Its three entries resolve to `spiflash_start_default`, `spiflash_end_default` and the chip-check entry at `0x4ff1163c`. |
| DEBUG28 `esp_flash_noos_functions` at `0x4ff15238` | Start/end entries resolve to `0x4ff064dc` and `0x4ff064be`. They adjust CSR `0x7c1` and suspend/resume cache via HAL. The delay entry at `0x4ff13248` calls ROM delay. The temporary-buffer entry is null. |
| DEBUG28 GD read slot at `0x4ff168d8` | `esp_flash_read` loads the driver and its offset-64 read entry. In the archived GD driver table that entry resolves to the shared implementation named `spi_flash_chip_winbond_read` at `0x4ff12ff4`. The table and physical driver report establish which driver owns the callback. |
| DEBUG96 `probe_execute` at indirect instruction `0x4000ba58` | The descriptor tables at `0x4002a280` and `0x4002a294` resolve to eight assembly stubs, from `p4_probe_misa` through `p4_probe_illegal`. Their instruction and resume addresses are stored in the same descriptors. |
| Native trap entry | DEBUG28's entry calls `p4_trap_handler`, and the CLIC timer vector calls `p4_systimer_irq_handler`. DEBUG96's trap handler calls `p4_csr_probe_handle_trap`. On the guarded illegal-instruction path, the probe handler checks the active descriptor and fault PC before changing the saved return PC. |

The initializers above are ELF observations. Full qualification still requires
tracing the SPI host callbacks beneath the selected read implementation, the
pre-NOOS failure and logging paths, and the ROM boundary. No firmware changes or
new execution were needed to resolve these table entries. The scheduler-
independence gate remains **INCONCLUSIVE**.

## SPI host callbacks and initialization error paths

**Static verification PASS** for the selected DEBUG28 callback table and the
branches described below. The full scheduler-independence gate remains
**INCONCLUSIVE**. Physical and QEMU execution for this increment are
**NOT TESTED**. The historical DEBUG28 UART capture corroborates the successful
initialization and read path.

The archived ELF and UART capture are under
`backups/debug28-atomic-timer-fixed/`. The prior audit input manifest verified.
Local evidence `backups/phase4-spi-host.TG2bP9/` contains the slot verifier,
output, input hashes and verified evidence manifest. From the project root,
set `P4_OBJDUMP` to Espressif GNU objdump 2.43.1 and run
`python3 backups/phase4-spi-host.TG2bP9/verify.py`. The checked-out ESP-IDF
v5.5.1 source at `fcae32885b0296b32044cb99ecbdc50d98dddb83` provides field
names and branch semantics. The linked binary supplies addresses and targets.

### Default chip and selected SPI host

The static `default_chip` at `0x4ff151b0` contains the host instance
`0x4ff151d0`, a null chip-driver pointer and the NOOS table `0x4ff15238`.
`p4_flash_init` calls `esp_flash_init_default_chip` only if the global
default chip pointer is null. The historical log places chip detection and
DIO mode reporting between the BSP CPU banner and the successful NOOS marker.
The later BSP call to `esp_flash_app_disable_os_functions` writes the same
table used by the static default initializer. The separate SDK application
initializer can enable the OS callbacks. Its existence in the ELF does not
establish execution on the BSP CPU0 entry path.

For the default flash instance, `memspi_host_init_pointers` installs the
driver table at `0x4ff152a4`. Its alternate GPSPI table is selected by a
different host configuration. These offsets are within that linked table.

| Host offsets | Resolved targets and role |
| --- | --- |
| 0, 4 | `spi_flash_hal_device_config` and `spi_flash_hal_common_command`, used for host setup and command transactions. |
| 8, 24 | `memspi_host_read_id_hs` and `memspi_host_read_status_hs`, selected by the ID and status paths. |
| 44, 48, 52 | `spi_flash_hal_read`, `spi_flash_hal_supports_direct_read` and `memspi_host_read_data_slicer`. The GD driver's shared read implementation uses the slicer and HAL read. The outer `esp_flash_read` checks whether it can read directly into the destination. |
| 60, 64 | `spi_flash_hal_configure_host_io_mode` and `spi_flash_hal_poll_cmd_done`. The GD chip's offset-120 entry resolves to the generic mode configuration that calls host offset 60. The HAL read and common-command paths dispatch through offset 64. |

The HAL read issues the transaction via MMIO, polls completion and copies data
from the controller buffer. The linked polling loop reads the command register
until it clears and has no software deadline. The reviewed callback chain has
no scheduled-task wait. Hardware completion is a separate prerequisite. The
temporary-buffer hook in the NOOS table is null. In `esp_flash_read`, an
ineligible destination that requires this hook yields the allocation error
without dispatching through the null entry. The archived BSP reads used the
internal buffer and passed the reference CRC and repeated-read checks.

### Early logs and failure branches

| Branch | Linked behavior |
| --- | --- |
| Detection, mode reporting and early size errors | The historical `detected chip: gd` and `flash io: dio` messages resolve to early logging sites calling `esp_log_timestamp` and then ROM `esp_rom_printf`. The size-detection and image/chip size mismatch branches use the same early logging mechanism when enabled. The timestamp queries `xTaskGetSchedulerState`. Its return value 1, defined as `taskSCHEDULER_NOT_STARTED`, selects the early timestamp and bypasses the tick-based branches. |
| Initialization return and BSP failure | Host setup and chip initialization failures are returned before the global pointer is published. `p4_flash_init` reports a failed default-chip initializer via ROM printf and returns failure. These failure branches were inspected statically. |
| Unsupported read I/O mode | The shared read callback calls the SDK logger if host mode configuration returns `ESP_ERR_NOT_SUPPORTED`. This remains reachable after selecting NOOS. The tag-level path can call `xQueueCreateMutex` when `s_log_mutex` is null, before the scheduler-state check. The check bypasses semaphore take/give when the scheduler has not started. The linked `esp_log_vprint_func` initializer is Newlib `vprintf`. Its `__getreent` queries the current task handle and falls back to global reentrancy storage for a null handle. This is a conditional SDK/FreeRTOS dependency distinct from a requirement for a scheduled task. |

The logged successful path uses the early timestamp branch and requires SDK
helpers. The unsupported-mode branch and its allocator, Newlib stream locking
and output hooks remain unqualified by physical fault evidence. The linked
HAL loop and external ROM implementations also remain outside the established
failure-recovery coverage. Continue qualifying those boundaries and define
the bounded failure behavior required for the autonomous flash path.

## Error output and SPI completion contract

**Static verification PASS** for the selected allocator, locking, output and
completion edges in the archived DEBUG28 ELF. The unsupported-mode branch and
loss of SPI command completion remain **NOT TESTED** on hardware. The Phase 4
scheduler-independence gate remains **INCONCLUSIVE**.

The conditional error logger can reach `xQueueCreateMutex` before its
scheduler-state guard. The linked allocation chain is
`xQueueCreateMutex → xQueueGenericCreate → pvPortMalloc → heap_caps_malloc`.
On allocation failure, the heap wrapper can call a registered
`alloc_failed_callback`. The linked function tests this pointer for null.
A runtime callback value was not captured. The Newlib stream lock is a
separate path from the logging tag mutex. In `lock_acquire_generic`,
both an existing lock and a null lock bypass queue acquisition when
`xTaskGetSchedulerState` returns `taskSCHEDULER_NOT_STARTED`. In the null
case this also bypasses lazy initialization of that stream lock.

The default Newlib output entry calls `__getreent` and `_vfprintf_r`.
The linked stream writer `__swrite` delegates to `_write_r`, which
dispatches through a per-file-descriptor VFS entry. The linked console
writer forwards to `write`. ESP-IDF v5.5.1 initializes the UART VFS
transmit callback to the FIFO-based `uart_tx_char`. The ELF contains
that MMIO routine and `uart_write`'s indirect transmit call. The actual
file-descriptor binding and transmit callback were not sampled on the
unexecuted error path, so that path cannot be treated as a guaranteed
ROM UART write. The successful archived boot messages used the separately
resolved `esp_rom_printf` entry. ROM implementation internals remain
outside the ELF's evidence.

The archived `spi_flash_hal_read` and the ESP-IDF v5.5.1 source show
why a timeout in the current BSP wrapper cannot handle a stuck command.
The HAL calls `poll_cmd_done` synchronously while the NOOS transaction
owns the cache guard. The callback returns void. On its normal return,
the HAL reads controller data and reports success. A deadline checked
after `esp_flash_read` returns cannot cover the stuck loop. Returning
early from the existing callback could expose incomplete data and allow
cache restoration with a transaction still active.

The bounded-failure design must put completion and error propagation at
the transaction layer, with a verified controller-quiescence and cache
recovery sequence before returning a recoverable error. A supervisor
reset is a separate alternative under [ADR-0016](../../decisions/ADR-0016-production-watchdog.md).
The current loader disables the RTC watchdog at entry. A change to that
policy requires an approved reset design and reset-domain validation.
No firmware change was made during this audit.

A bounded transaction candidate should first pass the established
FLASH-01 through FLASH-06 checks. A controlled test must then distinguish
completion before the deadline from a command held busy through the
deadline. For a recoverable result, require an error, no copy of the
timed-out chunk, controller idle with the cache state restored, and a
successful subsequent read. If quiescence cannot be verified, require the
defined fail-stop or reset path with attributable diagnostics before any
image handoff. The deadline must come from the command timing and a
verified time source available with cache suspended. No deadline or
abort sequence has been qualified.

Local `backups/phase4-flash-error.qYwogV/` contains the exact branch
extractor, selected disassembly and verified input and evidence manifests.
From the project root, run
`python3 backups/phase4-flash-error.qYwogV/verify.py` against the archived
disassembly to reproduce the extracted branches.
