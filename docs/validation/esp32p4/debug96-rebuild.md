# Validation record — DEBUG96 diagnostic rebuild

| Field | Value |
| --- | --- |
| Run identifier and observed date | Phase 4 DEBUG96 profile rebuild, 2026-12-10 |
| Requirement and related ADRs | Reproduce the diagnostic build and compare the retained ABI with the [DEBUG96 reference](README.md#debug96-dedicated-physical-run). [ADR-0005](../../decisions/ADR-0005-systimer-baseline.md), [ADR-0009](../../decisions/ADR-0009-flight-recorder-abi.md), [ADR-0010](../../decisions/ADR-0010-rwdt-diagnostic-reset.md), [ADR-0011](../../decisions/ADR-0011-protected-csr-diagnostics.md), [ADR-0012](../../decisions/ADR-0012-cycle-counter-diagnostics.md). |
| Verification or validation class | Static build and binary verification, plus host software regressions |
| Environment | Debian GNU/Linux 13, x86-64. ESP32-P4 firmware target. |
| Source provenance | P4Linux `759024af52ada4415d5e0a374c7ad2be46afc12b` with pre-existing local changes. Kernel `35b257738` with local changes, outside this diagnostic build. Project source hashes and tracked diff are in the evidence directory. |
| Build provenance | ESP-IDF v5.5.1 at `fcae32885b0296b32044cb99ecbdc50d98dddb83`, Espressif GCC 14.2.0 (`esp-14.2.0_20241119`), GNU ld 2.43.1, Python 3.13.5, CMake 3.31.6, Ninja 1.12.1. ESP32-P4 BSP compile commands use `-march=rv32imafc_zicsr_zifencei_xesppie -mabi=ilp32f -Og`. |
| Evidence | Git-ignored local directory `backups/debug96-rebuild.KTILB2/`. Run logs, tool versions, source hashes, effective SDK configuration, artifact digests and binary inspections are retained there. |
| Baseline and regressions | `backups/debug95-cycle-ready/` contains the reference BIN, ELF and map. The separate `backups/debug96-rwdt-validation/` contains the physical run. Both archive manifests verified. |

## Objective and acceptance criteria

Build the current sources in fresh output directories with the archived Flight Recorder, CSR and cycle profile. Verify ELF class, machine, ABI, load segments, the retained section and its DWARF field offsets against the reference. Classify any differences in allocated ELF sections and firmware segments before considering a board run. Run the existing host ABI and core tests with strict C11 compiler diagnostics.

## Procedure

From the repository root, activate the existing ESP-IDF environment and use a private copy of the input configuration for each build. The evidence directory contains the executed procedure and both build logs.

```bash
export PYTHONDONTWRITEBYTECODE=1
. third-party/esp-idf/export.sh
run=$(mktemp -d "$PWD/backups/debug96-rebuild.XXXXXX")
for attempt in a b; do
    mkdir "$run/$attempt"
    cp bootloader/esp32p4/sdkconfig.flight-recorder-cycle "$run/$attempt/sdkconfig"
    idf.py -C bootloader/esp32p4 -B "$run/$attempt/build" \
      -D "SDKCONFIG=$run/$attempt/sdkconfig" \
      -D P4_LINUX_BOOT=OFF -D P4_LINUX_ENTER=OFF -D P4_RETENTION_TEST=OFF \
      -D P4_FLIGHT_RECORDER_TEST=ON -D P4_CSR_PROBE_TEST=ON -D P4_CYCLE_TEST=ON build
done
cc -std=c11 -Wall -Wextra -Werror -Iinclude tests/flight-recorder/test_abi.c -o "$run/test_abi"
cc -std=c11 -Wall -Wextra -Werror -Iinclude tests/flight-recorder/test_core.c lib/p4fr/p4fr_core.c -o "$run/test_core"
"$run/test_abi"
"$run/test_core"
```

The verification uses the cross-toolchain's `readelf` and `objdump`, ESP-IDF's `esptool.py` in offline image inspection mode and byte comparisons of allocated ELF sections and firmware segments. The evidence directory contains `inspect.sh` and its comparison utilities.

## Results

| Check | Expected | Observed | Result | Evidence locator |
| --- | --- | --- | --- | --- |
| Clean diagnostic builds | Existing profile compiles and links in fresh directories | Both builds completed with zero compiler or linker warnings. | PASS | `a/build.log`, `b/build.log` |
| Effective configuration | Same Kconfig values and diagnostic options | Both generated headers and JSON configurations match the reference build byte for byte. All 946 compile commands match after normalizing the output path. | PASS | `a/effective-profile.txt`, `b/effective-profile.txt`, `compile-commands-comparison.log` |
| ELF and retained section | ELF32 RISC-V, ILP32F, matching entry and load layout. One 8 KiB retained object. | Entry `0x4ff00328` and all seven load segment layouts match. `.rtc_noinit` is writable `NOBITS` at `0x50108080–0x5010a080` (exclusive end), with size `0x2000` and 128-byte alignment. The `flight_recorder` symbol occupies the whole section. | PASS | `elf-inspection.log` |
| Recorder ABI | Header 128 bytes, event 32 bytes, 252 slots. Matching member sizes and offsets. | All three DWARF structure sizes and member offsets match, including events at offset 128 and commit at offset 28. | PASS | `abi-reference.log`, `a/abi-layout.log`, `b/abi-layout.log` |
| Firmware differences | Explain all differing loadable bytes and integrity fields | The six segment addresses and sizes match. Only build metadata differs within the payload. Every image checksum and validation hash verified. | PASS | `a/compare-reference.log`, `b/compare-reference.log`, `compare-rebuilds.log`, `image-info.log` |
| Flight Recorder host regressions | ABI and core cases pass with strict compilation | FR-ABI01 and all 12 core cases passed. Tests include simulated interrupted-write recovery and corruption detection. | PASS | `host-tests.log` |
| QEMU and new physical execution | Outside the scope of this build and static comparison | No emulator run, board execution, or flash readback for the rebuilt artifacts. | NOT TESTED | [DEBUG96 physical baseline](README.md#debug96-dedicated-physical-run) |

## Artifact comparison

| Build | BIN SHA-256 | ELF SHA-256 | Map SHA-256 |
| --- | --- | --- | --- |
| DEBUG96 reference | `d74647af5520b043e853593c65e68a66265730e4d263362f21e279b41a4df020` | `915cdca38fde900f1a009c97dac10f41af58fe25e888fed2314b9013d217fb7f` | `b46e7217bd0c9905d2e0777f5a1648ef313eac640ddde32aaa8092b38aaf61ee` |
| Clean build A | `a32d820f2056a99140119046f257aa1588aaf4fb241ca35996f5ac50f1dc1695` | `a12c0fcc71678f7132994911bfe1f72290dd784bd036e94f36b974052bd19fe3` | `88bcd698bc55202f2845ae052897bf47951999a74a4bd2c76c6107bf549b07c9` |
| Clean build B | `946554413f8c120e5b762d18394c17119a6c05d4e650995ff04de212e1361292` | `a2d42676371735bf5fea446b86e5f5e45227bd83b46106c127cf457e0cc3e707` | `88bcd698bc55202f2845ae052897bf47951999a74a4bd2c76c6107bf549b07c9` |

`CONFIG_APP_COMPILE_TIME_DATE=y` puts the compile date and time in `.flash.appdesc`. Those fields account for all allocated ELF byte differences. The non-allocated changes are in `.debug_str` and `.debug_info`, which contain the different build directory and associated DWARF references. Both rebuilt maps share a digest. Relative to the reference, the normalized map differences are in the debug section sizes and offsets.

The BIN embeds the ELF SHA-256 in the application descriptor. Each rebuilt BIN differs from the reference by 38 bytes across its six segment payloads, comprising six timestamp bytes and 32 hash bytes. The BIN image header matches. The checksum and appended validation hash reflect the new payload and pass offline verification.

## Limitations and follow-up

The existing timestamped profile produces different BIN and ELF hashes across clean builds. The executable bytes, linked addresses and retained ABI are repeatable in the observed environment. The two rebuilds used the current local sources and one host. The DEBUG96 physical result applies to the installed diagnostic profile recorded in the historical capture. The rebuilt artifacts have no physical run of their own. The Phase 4 scope still requires a separately defined objective for further integration.
