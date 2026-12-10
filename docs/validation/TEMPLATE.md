# Validation record — test or milestone ID

| Field | Value |
| --- | --- |
| Run identifier and observed date | DEBUG, BOOT or test ID. Use unknown if unavailable. |
| Requirement and related ADRs | Links and exact scope |
| Verification or validation class | See the test strategy |
| Environment | Host or emulator and settings, or board, silicon and setup |
| Source provenance | P4Linux revision, kernel revision, local changes |
| Build provenance | Toolchain, effective configuration, commands, artifact hashes |
| Evidence | Log and artifact locators, checksums when available |
| Baseline and regressions | Earlier run, expected differences and workload |
| Status | PASS, FAIL, PARTIAL, INCONCLUSIVE, NOT TESTED, IN PROGRESS, REGRESSION or BLOCKED |

## Objective and acceptance criteria

Define observable checks, test inputs, units, limits and failure conditions before the run.

## Procedure

Record exact commands or ordered monitor input. For hardware runs include serial settings, reset conditions and capture boundaries. For performance or soak runs include measurement reference, duration and expected stability.

## Results

| Check | Expected | Observed | Result | Evidence locator |
| --- | --- | --- | --- | --- |
| TBD | TBD | Pending | NOT TESTED | TBD |

## Limitations and follow-up

Record unexpected behavior, missing provenance, assumptions, reruns and remaining acceptance checks.
