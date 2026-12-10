# Phase 5 clean native kernel builds

| Field | Value |
| --- | --- |
| Scope | Linux 6.18 RV32 NOMMU on ESP32-P4, CPU0. Periodic 250 Hz control and high-resolution one-shot. |
| Provenance | P4Linux `759024a`, kernel `p4linux-dev` at `35b257738` with the existing local source changes matching the archived [resumption preflight](phase5-linux-systimer.md#phase-5-resumption-preflight). |
| Toolchain | Debian RISC-V GCC 14.2.0 and GNU Binutils 2.44. The compiler and linker identities match the effective configuration. |
| Reference | [Physical periodic and one-shot qualification](phase5-linux-systimer.md#dedicated-physical-run). |
| Evidence | Local `backups/phase5-resumption.HsaxaS/`. |

## Procedure and acceptance

From the repository root, set `run` to the absolute archive path.
Copy the archived periodic and one-shot effective configurations to
separate new output directories, use Kbuild `olddefconfig` and require
the configurations to remain byte-identical. Build each Image with the
existing cross toolchain using:

```bash
bash "$run/build-native.sh" "$run" periodic
bash "$run/build-native.sh" "$run" oneshot
```

The procedure uses separate Kbuild output trees and leaves the kernel
source tree as the shared input. Verify the tracked diff and the three
untracked kernel source hashes before and after the builds. Record
compiler, linker, ELF program headers, entry point, symbol table,
effective configuration and SHA-256 for the final Image, `vmlinux`
and P4IMG.

Use the reference DTB and initramfs bytes from the earlier board run to
isolate the kernel build variable. Package both with the repository
tool and compare the resulting P4IMG files against the archived
artifacts. Independently validate the header and payload CRCs, type,
flags, placement and partition capacity. Verify the DTB's selected
CPU, PSRAM, CLIC parent, timer and UART IRQs and the exact initramfs
bounds.

For each kernel, require an ELF32 little-endian RISC-V soft-float ELF
with entry offset zero and no interpreter or external dynamic
dependencies. Check the linked CLIC, clocksource and clockevent
symbols and the one-shot high-resolution path. The native Linux
header must describe zero text offset and a memory extent that stays
below the initramfs at `0x48400000`. The P4IMG must reproduce the
raw kernel Image and fit the native 4 MiB kernel partition.

The current scope ends at compiled and verified artifacts. Physical
execution of these new Images is a distinct validation step.

## Results

| Check | Observation | Result |
| --- | --- | --- |
| Clean Kbuild and packaging | Both fresh builds, final links and P4IMG outputs completed. No warning or error was recorded in either build log. Each resulting configuration remains byte-identical to its archived physical reference. | PASS |
| Native ABI and address range | Both are little-endian ELF32 RISC-V with RV32 NOMMU, M-mode and CPU0 configuration, soft-float ABI and entry offset zero. No interpreter or external dynamic dependency. RELATIVE and NONE are the only linked relocation types. Both retain native CLIC and SYSTIMER. High-resolution tick symbols are present in one-shot. | PASS |
| Flash/image and PSRAM bounds | P4IMG headers and both CRCs checked, exact raw Image inside each package. Both fit the 4 MiB kernel partition and end below the initramfs. The reservation check uses the greater of the header footprint and stored payload, matching the BSP validator. | PASS |
| Timer objects | The ESP32-P4 clocksource and clockevent objects match byte-for-byte across the two fresh builds after debug stripping. | PASS |
| DTB and initramfs | Repackaged images match the earlier physical artifacts byte-for-byte. The DTB selects CPU0 and 32 MiB, uses CLIC IRQ27 for SYSTIMER and IRQ28 for UART, and specifies initramfs `0x48400000–0x484e2800`. | PASS |
| Physical native execution | These exact new binaries have not run on the board. The prior physical periodic and one-shot results remain the references. | NOT TESTED |

| Profile | Raw Image | Header footprint | Required PSRAM end, exclusive | Payload CRC32 | P4IMG SHA-256 |
| --- | ---: | ---: | --- | --- | --- |
| Periodic, 250 Hz | 3,117,632 bytes | 3,111,512 bytes | `0x482f9240` | `0x44777fe1` | `bab33087c6c71b8e5bad915ac295c8dab5497b5bfa12218072587d5e3d89067c` |
| High-resolution one-shot | 3,142,296 bytes | 3,136,176 bytes | `0x482ff298` | `0x35056f2d` | `38adf1d58793c9d3a41ef207c8bd9434cb4c64d0975d513fc5c670e7e4fb43ab` |

Both payload sizes and memory footprints match the archived mode-specific
images. The raw Image deltas are confined to `.init.data`, `.rodata`,
`.notes`, `.data` and `.dynsym`. The one-shot ELF detail attributes
the changes to the embedded default root filesystem timestamps, kernel
build string and its symbol size, and build ID. No execution test is
inferred from the matching executable sections. The exact deltas,
artifact hashes and independent verification logs are in the evidence
directory. The before/after tracked diff and untracked source hash
checks passed. This increment did not change firmware or flash.

The earlier QEMU preflight passed with archived virt artifacts. These
new outputs target the native ESP32-P4 board profile.

The [subsequent physical regression](phase5-native-physical-regression.md) records execution of these exact new images on the board.

## Source candidate reconstruction

On 2026-12-10, the [versioned patch series](../../../patches/linux/esp32p4/README.md)
was applied to a separate clean v6.18 tree. Every affected source
file matched the native kernel worktree byte-for-byte, including
the three diagnostic source additions. Both effective configurations
were byte-identical after `olddefconfig`.

The one-shot profile completed a fresh build with GCC 14.2.0 and
Binutils 2.44 with no compiler or linker warnings recorded. ELF,
P4IMG and DTB checks passed. The ELF is RV32 little-endian soft-float
with entry offset zero and native CLIC and clockevent symbols.
The effective image extent ends at `0x482ff298` and the P4IMG fits
the 4 MiB kernel partition. The DTB payload and packaged DTB and
initramfs matched the earlier physical artifacts byte-for-byte.

| New one-shot artifact | SHA-256 |
| --- | --- |
| Image | `5005c1ccb032d5d4bf4d32c3e02877bf2e8f650e34264c230c891731beb1353d` |
| vmlinux | `a755852ea787706842a1f4689fceb75b81dcd9c48d4b2442ee52b90d874d0012` |
| kernel.p4img | `6164b4e949a6d9b103e19be92315e4da03603561749666551677c237076ecf28` |

The new P4IMG carries payload CRC32 `0xd3284502`. Physical execution
of this new binary is NOT TESTED. The [IPC A/B](phase5-ipc-pipeline.md#physical-ab-and-recovery)
used the earlier reference binaries, verified in flash by digest.
