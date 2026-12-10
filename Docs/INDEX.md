---
description: Libremidi4UE documentation index; routes to every doc in this unit
type: reference
status: living
updated: 2026-12-10
---

# Libremidi4UE — documentation index

Read this first; it routes to every doc below. The authoritative API spec is the README and the source headers.

## Reference
| Doc | Open when |
|---|---|
| [../README.md](../README.md) | features, identifier fields, platform backends, FindClosestPort, device grouping |

## Decisions (immutable)
| ADR | Status | Decision |
|---|---|---|
| [adr-0001](decisions/adr-0001-libremidi-submodule-tracks-upstream.md) | superseded by adr-0003 | libremidi submodule tracks `celtera/libremidi` directly; fork retired once its winmidi patch merged upstream |
| [adr-0002](decisions/adr-0002-winmidi-timestamp-tick-correction.md) | superseded by adr-0004 | winmidi's raw-tick timestamp is corrected to true ns inside the Libremidi4UE wrapper, keyed on API + mode |
| [adr-0003](decisions/adr-0003-libremidi-fork-strategy.md) | accepted (rules 2-5 and 8 amended by adr-0011; date-fallback rationale amended by adr-0006; in-box port timing amended by adr-0008 and adr-0009: the in-box port is carried on main now) | libremidi is carried in the owner's fork: topic branches rebuilt into the `libremidi4ue` integration branch in a recorded order, tests in their own commits, fork `master` a pure mirror, immutable `libremidi4ue-pin-*` tags pushed before each pin, no UE code in the fork; leaf fixes are upstream PR candidates the owner files; in-box migration and port identity fork-only until the in-box ship (date fallback); drop-and-follow when upstream is equivalent; repoint to upstream when the delta is empty; UMP-only scope plus (q), (p); follow Microsoft's guidance |
| [adr-0004](decisions/adr-0004-winmidi-timestamp-correction-removed.md) | accepted | the ADR-0002 correction is deleted in the same commit as the bump past upstream `5c839a5`; a generic Windows-only WMS timestamp-domain cross-check is kept |
| [adr-0005](decisions/adr-0005-winmidi-input-group-addressing.md) | superseded by adr-0011 | winmidi input: per-message verdict over the block's group range `[first, first+count)`; MT 0x0 / 0xF and reserved types dropped on group-filtered ports; virtual ports deliver everything. Output half deferred to the port-identity redesign (interim rule noted) |
| [adr-0006](decisions/adr-0006-date-fallback-rationale-corrected.md) | accepted | amends the ADR-0003 date-fallback rationale only: 2027-01-15 is the end of Microsoft's permitted distribution window for preview binaries (Preview 9 release notes), not a built-in expiry; the date stays; all preview components are removed once the in-box API ships. ADR-0003 date-fallback rationale amended by ADR-0006 |
| [adr-0007](decisions/adr-0007-enable-cpp-exceptions-in-packaged-builds.md) | accepted | Libremidi4UE's runtime Build.cs sets `bEnableExceptions` and `bDisableAutoRTFMInstrumentation` (engine precedent: AudioCaptureRtAudio, ImageWrapper), so Win64 Game builds compile libremidi's throwing winmidi and C++/WinRT code with `/EHsc` like the Editor; keeping libremidi out of public headers and an exception-to-UE-error boundary are deferred with triggers (backlog) |
| [adr-0008](decisions/adr-0008-windows-midi-services-preview10-host-supplied.md) | accepted (decision 5 amended by adr-0011; decision 1 and Removal plan step 4 amended by adr-0009; version pin and 90-day term amended by adr-0010) | the Windows MIDI Services in-box port (`Windows.Devices.Midi2`, Preview 10) lives on branch `preview/winmidi-inbox` only (`main` stays on RC4 code until the API ships in-box, then the branch merges); the repo bundles no Microsoft binaries or projection headers, the host project supplies them under `<Project>/ThirdParty/WindowsMidiServices/`; full-path DLL preload in `StartupModule`; exception boundary in the wrapper; libremidi pinned to fork tag `libremidi4ue-pin-inbox-20261004`, separate from main's pin; supersedes adr-0003 rule 2's timing for the in-box port, for this branch only |
| [adr-0009](decisions/adr-0009-in-box-windows-midi-services-baseline.md) | accepted (decision 3 amended by adr-0011; decision 1's Preview 10 pin and decision 5's 90-day term amended by adr-0010) | the in-box Windows MIDI Services port is the baseline on `main` and the out-of-band RC4 path is retired (Microsoft withdrew the RC4 runtime on 2026-10-01): `main` takes `preview/winmidi-inbox` by fast-forward; one libremidi pin (`libremidi4ue-pin-inbox-20261004`, `0496dcd`) and the fork's integration branch `libremidi4ue` fast-forwarded to it; the Windows MIDI Services backend needs Windows 11 25H2 or later; amends adr-0008 decision 1 and Removal plan step 4, and adr-0003 rule 2's timing for the in-box API migration |
| [adr-0010](decisions/adr-0010-windows-midi-services-preview15-locked-api.md) | accepted (host file count amended by adr-0011: 167) | the host-supplied Windows MIDI Services files move from Preview 10 to the locked Preview 15 API (0.99.107-preview.15, current as of Preview 16); amends adr-0008 (version pin, 90-day term) and adr-0009 (decisions 1 and 5); API additions since Preview 10, no removals; the 90-day term was item 4 of the Preview 10 agreement, replaced by Microsoft on 2026-10-05, and the terms covering Preview 15 are event-based; projection generated with the union metadata, not `-in sdk` |
| [adr-0011](decisions/adr-0011-libremidi-upstream-chain-289-293.md) | accepted | the libremidi pin is upstream `master` + the open upstream PR chain #289-#293 taken whole (fork units dropped, their assertions ported to `Libremidi4UE.ChainEquivalence.*`), mimicked until upstream merges it, with a return trigger; the wrapper adopts the chain's Windows port identity as is (port = endpoint + UMP group + direction, `PortHandle`/`Ordinal` = group 0..15, `ClientHandle` -1, no shim); no virtual ports until microsoft/MIDI#1047 is fixed; the host set gains the COM extension `_i.c` (167 files, p4 first); supersedes adr-0005, amends adr-0003, adr-0008, adr-0009, adr-0010 |

## Design / WIP
| Doc | Status | Open when |
|---|---|---|
| [design-winmidi-ump-fixes.md](design-winmidi-ump-fixes.md) | historical (checkpoint A, 2026-10-03; section 2's order and every unit superseded by adr-0011) | before executing, reviewing or rebasing the 2026-10 winmidi UMP fix batch (checkpoint A: U0 baseline, #264, (q), U2 input dispatch, (p), U3 output group); the fork's recorded stack order; test strategy, probe verification, deferred units and triggers |
| [wip-winmidi-inbox-migration.md](wip-winmidi-inbox-migration.md) | replaced by upstream #289/#290 (adr-0011) | before touching Windows MIDI port identity/enumeration; before the in-box API migration or the port-identity redesign (its §1 points to the 2026-10 decision; its §4 is a 2026-09-23 history superseded by the audit) |

## Audits and evidence (point-in-time records)
| Doc | Status | Open when |
|---|---|---|
| [audit-winmidi-defects-2026-10-03.md](audit-winmidi-defects-2026-10-03.md) | point-in-time record (2026-10-03) | before touching any winmidi defect (ids a-ac), planning the fork/upstream fix batch, or bumping the libremidi submodule; file:line, severity, fix sketch, dependency graph and fix order per defect |
| [audit-winmidi-probe-2026-10-03.md](audit-winmidi-probe-2026-10-03.md) | point-in-time record (2026-10-03) | when you need the hardware evidence (Push 3 over Windows MIDI Services, pin vs upstream HEAD) behind defects (c), (d), (g), (j), (i), or the pass criteria for a fixed libremidi |
| [audit-winmidi-probe-cpA-2026-10-03.md](audit-winmidi-probe-cpA-2026-10-03.md) | point-in-time record (2026-10-03) | the checkpoint-A hardware verification (probe label `cpA`): (d), (g), (i), (p) rows passing, (c) still defective by design; the fork's new unit tests under MSVC |
| [audit-winmidi-probe-erae-2026-10-03.md](audit-winmidi-probe-erae-2026-10-03.md) | point-in-time record (2026-10-03) | the physical-input check of a SysEx-heavy USB controller (Erae 2) over Windows MIDI Services: callbacks carry one packet each (no 10-word batches), 9,059 finger messages intact through the checkpoint-A pin; scope and limits of that finding |
| [audit-winmidi-upstream-2026-10-03.md](audit-winmidi-upstream-2026-10-03.md) | point-in-time record (2026-10-03) | before filing, commenting on or tracking anything on upstream `celtera/libremidi` (issues/PRs sweep, Microsoft's in-box migration and porting-guide asks, upstream-only items N1-N10) |
| [audit-upstream-chain-2026-12.md](audit-upstream-chain-2026-12.md) | point-in-time record (2026-12-10) | evidence for adr-0011: pinned SHAs and the fork equality gate, each dropped fork unit and where its assertions went, accepted differences D1-D14, the `_i.c` provenance, the 2026-12-09 enumeration spike (runtime gate, identity shift per device, saved rows), what the PR bodies leave unverified, the checks run before the merge, a code reading of backlog rows (k), (ac), (w), (y) at the pin |

## Backlog
Open future work + deferrals: [`Docs/backlog.md`](backlog.md) — this unit's single TODO ledger.
