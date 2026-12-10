# Test strategy

Verification checks the implementation and artifacts against specified requirements. Validation checks behavior in the stated runtime environment. A test result applies to its exact profile, revision and criteria. The same run may support multiple checks if the evidence supports each one individually.

| Evidence class | Method and typical acceptance |
| --- | --- |
| Static verification | Inspect changes against ADRs, platform specs, ABI, register side effects, ordering, bounds and error paths. Identify assumptions and sources. |
| Compilation and linking verification | Record toolchain, effective configuration and diagnostics. Inspect build warnings, linked dependencies, section constraints and missing symbols. |
| Binary verification | Use readelf, objdump, nm and linker maps as applicable for ISA, entry, segments, sections, symbols and memory placement. Check generated DTB, image bounds and checksums. |
| QEMU validation | Run matched virt Image/initramfs with recorded CPU and memory settings. Assert boot, expected test output and exit behavior. |
| Physical hardware validation | Record board revision, firmware identity and UART settings. Exercise real traps, IRQs, timers, retention and reset cause. Capture the full serial trace. |
| Integration testing | Test interfaces end to end across loader, Linux and userspace. Verify exact DTB and initramfs pairing and peripheral data integrity. |
| Regression testing | Rerun affected earlier suites against a compatible baseline. Compare outputs and retain failing and later rerun evidence. |
| Performance testing | State clock source, independent reference if available, load, sample count and units. Record latency, throughput or frequency with the measurement limitations. |
| Security testing | Exercise denied accesses, invalid images, boundary conditions and error paths. Identify unexercised protections and security scope. |
| Long-duration stability testing | Define workload, duration, heartbeat and failure thresholds before running. Record reset reasons, anomalies and serial or recorder evidence throughout. |

## Run workflow

1. Select the requirement or milestone, the accepted ADRs and the test environment. Define acceptance criteria and affected regressions before executing.
2. Record both Git tree identities and local modifications, build tools and options, effective configuration and artifact hashes. Keep independent output directories when comparing builds.
3. Perform the applicable static, build and binary checks. Execute in QEMU or on the board as required by the criterion.
4. Save evidence before interpreting it. For reset tests capture pre-reset state, ROM reset cause, the first available post-reset state and the recovery operation. Use markers or a timestamped command log to identify each command.
5. Record a scoped result with the [run template](TEMPLATE.md), update the evidence index and surface regressions before advancing the milestone.

## Results and provenance

- `PASS` means the recorded evidence meets all acceptance criteria for the named check.
- `FAIL` means evidence shows an acceptance criterion was violated.
- `PARTIAL` or `INCONCLUSIVE` describes incomplete criteria or insufficient evidence to interpret an executed run. Identify the missing evidence.
- `IN PROGRESS` identifies a run underway. `REGRESSION` marks a failure against a previously validated baseline.
- `NOT TESTED` means the check lacks execution evidence. `BLOCKED` identifies the prerequisite that prevented execution.

Use relative locators for repo artifacts and identify local archives under `backups/` or `build/` as local. A directory label alone cannot establish a test result. Reference the exact file and checksum where available. Hardware PASS requires physical execution evidence. An earlier board PASS and a later regression can both be true for their respective builds. Experimental results and architectural approval have separate lifecycles.
