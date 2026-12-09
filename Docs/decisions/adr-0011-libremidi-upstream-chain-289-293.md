---
description: The libremidi pin becomes upstream master plus the open upstream PR chain #289-#293 taken whole (the fork's own units are dropped), mimicked until upstream merges it; the wrapper adopts upstream's Windows MIDI Services port identity as is; no virtual ports until microsoft/MIDI#1047 is fixed; the host file set gains the COM extension _i.c
type: decision
status: proposed
updated: 2026-12-10
supersedes: adr-0005
amends: adr-0003, adr-0008, adr-0009, adr-0010
---

# ADR-0011: Take the upstream libremidi PR chain #289-#293 whole and adopt its port identity

Status note: `proposed` until the Libremidi4UE pull request that carries it lands; the Confirmation
results below are recorded before that (the checks have not been run when this text was written).

## Context and problem statement

The libremidi pin `0496dcd` (fork tag `libremidi4ue-pin-inbox-20261004`, [ADR-0009](adr-0009-in-box-windows-midi-services-baseline.md))
is the fork's integration branch built from upstream `5c839a5` plus the fork units of
[design-winmidi-ump-fixes.md](../design-winmidi-ump-fixes.md) and the fork's own in-box port
(`fix/winmidi-inbox-api`). Observed pain on 2026-12-09:

- the fork's 20-commit delta conflicts with upstream `master` (`01d8ad5`) in six files, and its
  in-box port re-implements a backend upstream is replacing;
- the pin lacks upstream's SysEx rework, #284 (run-wise UMP delivery) and the port-identity fixes of
  defects (a), (c) and (e), which the fork deferred to a redesign (ADR-0003 rule 2);
- an upstream contributor opened a stacked chain that rewrites exactly this area against the
  Windows MIDI Services in-box API: #289 (runtime package and backend selection), #290 (one port
  per endpoint, group and direction), #291 (one native connection per endpoint per session, replug),
  #292 (batched sends and truncation handling in every backend), #293 (draft: virtual endpoints).
  None of it is merged.

No speculative benefit is used as a reason. ADR-0003 rule 4's exit trigger "upstream lands its own
in-box migration or port model" has NOT fired (nothing is merged), so this is not that rule's exit:
it is an owner decision.

## Owner decisions (2026-12-09 and 2026-12-10, relayed to this record)

- "Take upstream PR chain #289-#293 whole, mimic it until upstream merges, then return to upstream
  master + remaining fixes."
- "Thal assumes the new Windows MIDI Services, WinMM fallback as upstream built it."
- "The wrapper adopts upstream's Windows port identity as is (no shim, Ordinal stays 0-based, no
  numeric shift)" (09:51Z 2026-12-09; the cleanest design, not backward compatibility).
- "Take #293's code but Libremidi4UE creates no virtual ports until microsoft/MIDI#1047 is fixed"
  (backlog row with that trigger).
- Q1: fast-forward push of the fork branch, no fork pull request.
- Q3: drop both fork SysEx units (cmidi2 SysEx7 bound `b698e1d` + `5159334`; SysEx7 reassembly
  `7df360f` + `a3ad076`) for upstream's, record the differences, and add a backlog row "cmidi2
  convert: count clamp + 1021..1024-byte refusal - upstream candidate (owner files)".
- Q6: Mac is compile-only (the Mac gate); upstream's own macOS verification of #292 is noted as not
  run here.

## Considered options

- Keep the fork units and rebase them onto upstream `master` (rule 5's sync), waiting for the chain.
- Cherry-pick parts of the chain onto the existing fork stack.
- Take upstream `master` plus the whole chain, drop every fork unit, keep only the fork notes file.

## Decision outcome

Chosen: the whole chain on upstream `master`, because the chain replaces the fork's units in the
same files, the merge is clean (0 conflicts, `git merge-tree` result tree `20458a9`), and a partial
take would itself be a new fork delta in exactly the area upstream is rewriting.

1. **Integration branch.** The fork branch `libremidi4ue` becomes a commit whose tree is upstream
   `master` `01d8ad5` merged with `upstream-pr/293` (head `2a193a4`; it contains #289 `39d5e4d`,
   #290 `8be6db6`, #291 `16d9971`, #292 `d3bb15c`) plus the fork notes file `LIBREMIDI4UE.md`, and
   nothing else. Its first parent is the previous tip `0496dcd`, so the branch advances by
   fast-forward and every earlier pin stays reachable (rule 6). The pinned commit is `7c90e29`
   (local branch `libremidi4ue-next` until pushed). Before the push and again before the tag an
   equality gate holds: `git diff --exit-code <tip> <reference> -- . ':!LIBREMIDI4UE.md'` exits 0, no
   `ump_batch` file is left, and upstream `master` and `upstream-pr/293` are both ancestors.
2. **Port identity adopted as is.** On Windows MIDI Services a port is endpoint + UMP group +
   direction: `port` = group 0..15, `client` = -1, `port_name` = the function block's name (the group
   terminal block's until discovery has all declared blocks), `display_name` =
   `<device> (Group n, <block>)` with n = group + 1. The wrapper passes it through: `PortHandle` and
   `Ordinal` are the 0-based group, `ClientHandle` -1. No shim and no numeric shift. Saved bindings
   are re-bound by the consumer from saved values (Thal: identity generation, exact legacy rule,
   one-time re-save, recorded in its own ADR), never by hand edits.
3. **No virtual ports.** #293's `open_virtual_port` and `virtual_endpoint_id` are compiled (the chain
   defines `LIBREMIDI_WINMIDI_HAS_VIRTUAL_DEVICE` unconditionally; compiling it out would be a fork
   patch) but Libremidi4UE never calls `open_virtual_port`, until microsoft/MIDI#1047 (service
   teardown deadlock on close) is fixed and the chain's `winmidi_virtual_smoke` passes on a host with
   that fix. Review lens for every wrapper change: "does it add `open_virtual_port`?".
4. **Host file set.** The chain includes `WindowsMidiServicesAppSdkComExtensions_i.c` inside its
   `__has_include` guard on the `.h` (`winmidi/com.hpp`). The host set under
   `<Project>/ThirdParty/WindowsMidiServices/Win64/include/` gains that file, copied from the same
   Preview 15 package; the set is 167 files (ADR-0010's count was 166).
   `WindowsMidiServices.Build.cs` stops the build with a `BuildException` naming the missing `_i.c`
   and its package when the `.h` is present without it. This is a p4-before-git step (the root
   project's "Order when both change" says git first): the p4 change is additive and unused by the
   old pin, so it lands first; the pull request body carries `Requires p4 >= <change>`.
5. **Pins and tags.** The fork tip is tagged `libremidi4ue-pin-20261209` (suffix `-a` on retry) at the
   exact pushed SHA, pushed before the Libremidi4UE commit that pins it is pushed (rule 6).
6. **Accepted behaviour differences.** Every dropped unit's assertions are ported to Libremidi4UE
   automation tests (`Libremidi4UE.ChainEquivalence.*`) and run on every verify; where the chain
   differs, the test asserts the chain's behaviour and names the difference. The differences D1-D13
   and their evidence are in [audit-upstream-chain-2026-12.md](../audit-upstream-chain-2026-12.md);
   the ones with a user-visible effect: an output UMP keeps its own group (stamping the port's group
   moves to the caller; Thal does it at one choke point), a MIDI 1 reader's SysEx is capped at
   4096 bytes and one message is assembled at a time, a SysEx7 count above 6 drops the message,
   and cmidi2's direct `midi2_to_midi1::convert` refuses 1021..1024 data bytes and does not clamp a
   count above 6 (unreachable from the library's own input and output paths and from this plugin).
7. **Recorded order.** Rule 5's recorded order is now "reference tree = upstream `master` + the chain's
   last head (`upstream-pr/293`)", replacing the stack table of design-winmidi-ump-fixes.md section 2.

### Return trigger

The chain's state is checked with `gh pr view` at every Libremidi4UE change that touches the pin and on
the backlog row's date.

| State of the chain | Action |
|---|---|
| #289-#293 all merged into `celtera/master` | Return: a new ADR; the submodule points at the upstream SHA (no fork tag needed for a celtera SHA); carry only remaining fork fixes (today none; the cmidi2 clamp only if the owner chooses to carry it); `LIBREMIDI4UE.md` removed or reduced to the carried list. |
| #289-#292 merged, #293 still draft or open | Partial return: reference tree = upstream `master` + `upstream-pr/293` re-merged as the only delta; equality gate, audit and tag again. Libremidi4UE uses nothing from #293, so the owner may instead return to plain upstream `master` without #293. |
| Any of #289-#292 closed unmerged, or rewritten with different content | Re-evaluate with the owner under rule 4; the existing pin tag stays valid; no automatic action. |
| A recorded head SHA moved | Re-pin before the next pin bump and before a Libremidi4UE pull request that changes the pin merges; at once if the moved diff touches `winmidi/`, `ump_stream`, `conversion` or `midi_stream_decoder`. |
| No movement | 2027-03-09 (three months, rule 4's interval): the owner re-evaluates (dated backlog row). |

### Amendments

- **Supersedes [ADR-0005](adr-0005-winmidi-input-group-addressing.md).** Its per-message verdict over a
  block's group range and its interim output rule no longer exist: a port is one group, the
  group-bearing set (MT 0x1-0x5, 0xD) is upstream's `ump_matches_group`, groupless and reserved types
  are still not delivered to a group port, and explicit output UMPs keep their own group. Its
  Confirmation (fork dispatch tests, probe rows) is replaced by `Libremidi4UE.ChainEquivalence.*`.
- **Amends [ADR-0003](adr-0003-libremidi-fork-strategy.md)** rules 2 (the deferred in-box migration and
  port model are taken from upstream now), 3 (the "tests survive the drop" clause is met by porting the
  dropped units' assertions into Libremidi4UE's automation tests, not by a carried fork test commit),
  4 (applied by owner decision, not by its trigger), 5 (recorded order, decision 7) and 8 ((q) and (p)
  are dropped). Rules 1, 6, 7 and 9 stand.
- **Amends [ADR-0009](adr-0009-in-box-windows-midi-services-baseline.md)** decision 3 (pin `0496dcd` ->
  `7c90e29`; the port-identity redesign it kept waiting is done by upstream's model) and
  [ADR-0008](adr-0008-windows-midi-services-preview10-host-supplied.md) decision 5 (the libremidi pin
  it names). ADR-0008 decisions 2-4 (host-supplied files, full-path preload, exception boundary) stand:
  the chain's runtime gate (#289) asks for Windows build 26200 or later and an activatable `MidiApi`
  factory, which the preloaded app-local DLL provides on a machine where the API is not in-box.
- **Amends [ADR-0010](adr-0010-windows-midi-services-preview15-locked-api.md)**: the host set is 167 files
  (decision 4 above).
- ADR-0004 is untouched; its timestamp cross-check is re-verified at the owner's device acceptance.

### Consequences

- Good: no carried fork code; the pin is upstream's code plus one notes file, so the return to
  upstream is a repoint.
- Good: the port-identity defects (a), (c), (e) and one connection per endpoint (h) are fixed in the
  shape Microsoft's model has (endpoint + group + direction).
- Accept: every saved Windows MIDI Services binding changes identity; consumers re-bind from saved
  values (Thal), and a row its saved values cannot decide is re-picked once.
- Accept: the chain is open and #293 is a draft; heads can move (return trigger).
- Accept: the differences D1-D13; `on_raw_data` sees a run of a port's group, not one message.
- Accept: below Windows build 26200 the Windows MIDI Services backend is not offered and WinMM is used,
  exactly as upstream built it (owner decision: Thal assumes Windows MIDI Services).
- Accept: Mac coverage of #292's CoreMIDI change is compile-only here.
- Rejected rebasing the fork units: they conflict with the chain in the same files and would be
  dropped when it merges.
- Rejected cherry-picking parts of the chain: a new fork delta in the area upstream is rewriting.

### Confirmation

Checks (results recorded here before the pull request lands):

- The equality gate of decision 1 exits 0 (run 2026-12-10 on the local branch: diff exit 0, no
  `ump_batch` file, `01d8ad5`, `2a193a4` and `0496dcd` are ancestors of `7c90e29`).
- `git ls-remote --tags origin` on the fork lists `libremidi4ue-pin-20261209` at `7c90e29` before the
  pin commit is pushed.
- The chain's own libremidi tests with libremidi's CMake on Windows (MSVC) and once on the Mac, live
  virtual tests off. Not run yet.
- `verify -Git Plugins\Libremidi4UE`: builds the editor and game targets and runs
  `Libremidi4UE.PortIdentity.*` and `Libremidi4UE.ChainEquivalence.*`. Not run yet.
- `git grep open_virtual_port Source/Libremidi4UE` finds only the comments that forbid it.
- The owner's device walk on the new pin (Erae 2, Midi Fighter Twister, Push 3). Not run yet.
