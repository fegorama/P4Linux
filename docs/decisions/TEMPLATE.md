---
id: ADR-NNNN
status: proposed
validation: not-tested
recorded: YYYY-MM-DD
decision-date: unknown
---

# ADR-NNNN — Decision title

## Context and problem statement

Describe the issue, affected platform or subsystem, and the scope of the decision.

## Decision drivers and constraints

Record the hardware, Linux NOMMU, upstream integration, performance and reliability constraints that affect the choice. Cite authoritative hardware specifications where the decision depends on registers, clock or reset domains, privilege modes, memory ordering or silicon revision.

## Considered options

Describe the viable options and trade-offs, including the existing design where relevant. Identify options reconstructed for comparison when the original discussion is unavailable.

## Proposal

Describe the candidate and decision rationale, or state the open question when selection is pending. On acceptance, use the heading **Decision outcome** and record the chosen option. Record the decision date if verified, the approval basis and the scope. Cross-link any ADR this decision supersedes.

## Consequences

Describe implementation impact, compatibility and migration, security implications, accepted trade-offs and what would trigger reconsideration.

## Validation

Define observable acceptance and regression criteria. Identify static verification, QEMU and physical hardware checks where applicable. List dependencies and limitations.

| Check | Environment and build | Result | Evidence |
| --- | --- | --- | --- |
| Describe the check | Board or emulator, silicon revision, configuration and source revision when available | NOT TESTED | DEBUG or BOOT identifier, log path, and artifact fingerprint when available |

Report actual results and preserve earlier failures or inconclusive results when recording a rerun. Track validation independently from owner approval.

## References

Link affected components, related ADRs, milestones, source revisions and evidence. Identify whether each commit belongs to the project repository or the kernel tree. Mark missing provenance explicitly.

## Decision history

Record approval, rejection or supersession and the source of each change. Keep the original outcome and link the replacement ADR when superseded.
