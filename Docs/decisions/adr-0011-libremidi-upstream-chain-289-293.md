---
description: The libremidi pin becomes upstream master plus the open upstream PR chain #289-#293 taken whole (the fork's own units are dropped), mimicked until upstream merges it; the wrapper adopts upstream's Windows MIDI Services port identity as is; no virtual ports until microsoft/MIDI#1047 is fixed; the host file set gains the COM extension _i.c
type: decision
status: accepted
updated: 2026-12-10
supersedes: adr-0005
amends: adr-0003, adr-0008, adr-0009, adr-0010
---

# ADR-0011: Take the upstream libremidi PR chain #289-#293 whole and adopt its port identity

Status note: accepted with the Libremidi4UE pull request that carries it. Confirmation records the
checks run before the merge; the checks owed after the merge are named there and tracked in the backlog,
not recorded in this ADR.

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
- 2026-12-09 09:51Z, in full: "いや、上流の見分け方をそのまま受け入れた上で、ラッパー側も上流の見分け方をそのまま受け入れる
  べきだと思う。そこで数値のズレを起こすべきではない。むしろ結び直しを手動もしくは君がやることの方が、適切な形であると思う。
  広報互換を求めるのではなく、設計が一番綺麗な形にするべきです、ここは。" ("広報互換" is the voice transcription of
  後方互換, backward compatibility.) In English: accept upstream's way of telling ports apart, and the wrapper takes it
  as is too (no shim, `Ordinal` stays the 0-based group); no numeric offset there; re-binding by hand, or done by
  Claude, is the appropriate form; not backward compatibility, the cleanest design.
- 2026-12-09 10:05Z: narrows the re-binding: it must work on any machine; saved rows re-bind from their saved values
  (no per-machine hand edit of the saved configuration), and where that is impossible the result says so; Thal
  assumes Windows MIDI Services on Windows; the WinMM fallback is upstream's, as upstream built it.
- "Take #293's code but Libremidi4UE creates no virtual ports until microsoft/MIDI#1047 is fixed"
  (backlog row with that trigger).
- Q1 (2026-12-10, about 08:26 JST): fast-forward push of the fork branch, no fork pull request.
- Q3 (2026-12-10 08:28 JST, "推奨で。", the recommended form): drop both fork SysEx units (cmidi2 SysEx7
  bound `b698e1d` + `5159334`; SysEx7 reassembly `7df360f` + `a3ad076`) for upstream's, record the differences,
  and add a backlog row "cmidi2 convert: count clamp + 1021..1024-byte refusal - upstream candidate (owner
  files)". With the decision to take the chain whole, Q3 is the owner's ruling on how ADR-0003 rule 3 applies to
  this drop (Amendments).
- Q6 (2026-12-10 08:28 JST, "ビルドだけでいいかな。", the build is enough): Mac is compile-only (the Mac gate);
  libremidi's own tests are not run on the Mac, and upstream's own macOS verification of #292 is noted as not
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
   `Ordinal` are the 0-based group, `ClientHandle` -1. No shim and no numeric shift (09:51Z). Saved
   bindings are re-bound by the consumer from its saved values, on any machine and without a
   per-machine hand edit of the saved configuration (10:05Z). A row its saved values cannot decide
   stays unbound and is reported, and is then re-bound once by hand or by Claude, the form 09:51Z
   names as appropriate. Thal does this under Thal ADR-0168
   (`Plugins/Thal/Docs/decisions/adr-0168-saved-midi-port-identity-rematch.md`, on Thal `main` at
   `c5ea1d2`: identity generation, an exact legacy rule, a one-time re-save); its stale Erae 2 rows
   on the working machine are re-bound by Claude once after the pin bump.
3. **No virtual ports.** #293's `open_virtual_port` and `virtual_endpoint_id` are compiled (the chain
   defines `LIBREMIDI_WINMIDI_HAS_VIRTUAL_DEVICE` unconditionally; compiling it out would be a fork
   patch) but Libremidi4UE never calls `open_virtual_port`, until microsoft/MIDI#1047 (service
   teardown deadlock on close) is fixed and the chain's `winmidi_virtual_smoke` passes on a host with
   that fix. Review lens for every wrapper change: "does it add `open_virtual_port`?". The rule is
   enforced by that review and by the comments at the wrapper's open calls only; no build or test
   check catches a call. microsoft/MIDI#1047 is tracked weekly by the root project's `Scripts/watch`
   task (p4 change 675).
4. **Host file set.** The chain includes `WindowsMidiServicesAppSdkComExtensions_i.c` inside its
   `__has_include` guard on the `.h` (`winmidi/com.hpp`). The host set under
   `<Project>/ThirdParty/WindowsMidiServices/Win64/include/` gains that file, copied from the same
   Preview 15 package; the set is 167 files (ADR-0010's count was 166).
   `WindowsMidiServices.Build.cs` stops the build with a `BuildException` naming the missing `_i.c`
   and its package when the `.h` is present without it. This is a p4-before-git step (the root
   project's "Order when both change" says git first): the p4 change is additive and unused by the
   old pin, so it landed first, as change 674 (submitted 2026-12-10); the pull request body carries
   `Requires p4 >= 674`.
5. **Pins and tags.** The fork branch `libremidi4ue` is pushed by fast-forward to `7c90e29` (Q1) and
   its tip is tagged `libremidi4ue-pin-20261209` (suffix `-a` on retry) at the exact pushed SHA.
   Rule 6's "pushed BEFORE the Libremidi4UE commit that pins it" is read as: the fork branch and the
   tag are pushed before this Libremidi4UE branch is pushed. The pin commit (`667458d`) exists only
   in the local clone until that push, so no remote names `7c90e29` before the tag does.
6. **Accepted behaviour differences.** Every dropped unit's assertions are ported to Libremidi4UE
   automation tests (`Libremidi4UE.ChainEquivalence.*`) and run on every verify; where the chain
   differs, the test asserts the chain's behaviour and names the difference. The differences D1-D14
   and their evidence are in [audit-upstream-chain-2026-12.md](../audit-upstream-chain-2026-12.md);
   the ones with a user-visible effect: an output UMP keeps its own group (stamping the port's group
   moves to the caller; Thal does it at one choke point), a MIDI 1 reader's SysEx is capped at
   4096 bytes and one message is assembled at a time, a SysEx7 count above 6 drops the message,
   and cmidi2's direct `midi2_to_midi1::convert` refuses 1021..1024 data bytes and does not clamp a
   count above 6 (unreachable from the library's own input and output paths and from this plugin).
7. **Recorded order.** Rule 5's recorded order is now "reference tree = upstream `master` + the chain's
   last head (`upstream-pr/293`)", replacing the stack table of design-winmidi-ump-fixes.md section 2.

### Return trigger

The chain's state is watched daily by a cloud watcher (a scheduled agent that tracks the five PR heads,
upstream `master` and upstream releases), and checked with `gh pr view` at every Libremidi4UE change that
touches the pin and on the backlog row's date. The in-box ship of Windows MIDI Services and
microsoft/MIDI#1047 are tracked weekly by the root project's `Scripts/watch` task (p4 change 675).

| State of the chain | Action |
|---|---|
| #289-#293 all merged into `celtera/master` | Return: a new ADR; the submodule points at the upstream SHA (no fork tag needed for a celtera SHA); carry only remaining fork fixes (today none; the cmidi2 clamp only if the owner chooses to carry it); `LIBREMIDI4UE.md` removed or reduced to the carried list. |
| #289-#292 merged, #293 still draft or open | Partial return: reference tree = upstream `master` + `upstream-pr/293` re-merged as the only delta; equality gate, audit and tag again. Libremidi4UE uses nothing from #293, so the owner may instead return to plain upstream `master` without #293. |
| Any of #289-#292 closed unmerged, or rewritten with different content | Re-evaluate with the owner under rule 4; the existing pin tag stays valid; no automatic action. |
| A recorded head SHA moved (reported by the cloud watcher) | Re-pin before the next pin bump and before a Libremidi4UE pull request that changes the pin merges; at once if the moved diff touches `winmidi/`, `ump_stream`, `conversion` or `midi_stream_decoder`. |
| No movement | 2027-03-09 (three months, rule 4's interval): the owner re-evaluates (dated backlog row). |
| Windows ships Windows MIDI Services in-box (reported by the root project's `Scripts/watch`) | Not a return of the pin: drop the app-local preload and the preview components per [ADR-0008](adr-0008-windows-midi-services-preview10-host-supplied.md) Removal plan steps 1-3 (the `.dll` and `.pri` leave the host project; the projection is regenerated from the in-box metadata or replaced by the SDK's own; the preload in `StartupModule` is removed) and [ADR-0006](adr-0006-date-fallback-rationale-corrected.md) item 3 (every preview component removed). Until then this ADR keeps the preload (Amendments, ADR-0008). Backlog row "In-box Windows MIDI Services". |

### Amendments

- **Supersedes [ADR-0005](adr-0005-winmidi-input-group-addressing.md).** Its per-message verdict over a
  block's group range and its interim output rule no longer exist: a port is one group, the
  group-bearing set (MT 0x1-0x5, 0xD) is upstream's `ump_matches_group`, groupless and reserved types
  are still not delivered to a group port, the virtual input is a group-0 port instead of taking
  every group (D14), and explicit output UMPs keep their own group. Its
  Confirmation (fork dispatch tests, probe rows) is replaced by `Libremidi4UE.ChainEquivalence.*`.
- **Amends [ADR-0003](adr-0003-libremidi-fork-strategy.md)** rules 2 (the deferred in-box migration and
  port model are taken from upstream now), 3, 4 (applied by owner decision, not by its trigger),
  5 (recorded order, decision 7) and 8 ((q) and (p) are dropped). Rules 1, 6, 7 and 9 stand. Rule 3
  (drop-and-follow) is amended in four ways for this drop, by the owner's decision to take the chain
  whole and his ruling Q3:
  1. "The tests survive the drop" is met by porting the dropped units' assertions into Libremidi4UE's
     automation tests (`Libremidi4UE.ChainEquivalence.*`), not by a carried fork test commit.
  2. "Never in what they assert" is relaxed: where the chain differs by an accepted difference
     (D1-D14), the ported check asserts the chain's behaviour and names the difference.
  3. A unit that is not equivalent is dropped, instead of staying rebased onto upstream's fix with
     only its difference: every unit with an accepted difference ((g)/(b), (d), (q), (p) and the
     span-bounds tests) is dropped.
  4. The units' probe rows are not part of the drop evidence: they were not re-run on the chain. The
     evidence is the ported tests, libremidi's own unit tests and the audit; the hardware half is
     the device walk owed after the merge (Confirmation). The same holds for rule 3's record in the
     backlog rows (ADR-0003 Confirmation: "a unit is dropped only on rule 3's evidence").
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
- Accept: the differences D1-D14; `on_raw_data` sees a run of a port's group, not one message.
- Accept: below Windows build 26200 the Windows MIDI Services backend is not offered and WinMM is used,
  exactly as upstream built it (owner decision: Thal assumes Windows MIDI Services).
- Accept: Mac coverage of #292's CoreMIDI change is compile-only here.
- Rejected rebasing the fork units: they conflict with the chain in the same files and would be
  dropped when it merges.
- Rejected cherry-picking parts of the chain: a new fork delta in the area upstream is rewriting.

### Confirmation

Run before the merge (results recorded here; details in the audit, section 7):

- The equality gate of decision 1 exits 0 (run 2026-12-10 on the local branch: diff exit 0, no
  `ump_batch` file, `01d8ad5`, `2a193a4` and `0496dcd` are ancestors of `7c90e29`); it is run again
  before the fork push and the tag.
- Windows builds, `MABOROSHIEditor` and `MABOROSHI` Win64 Development (2026-12-10): succeeded.
- Automation, headless (2026-12-10): `Libremidi4UE.*` 10 of 10 passed (`PortIdentity.*`,
  `ChainEquivalence.*`, `Timestamp.*`), `Thal.Midi*` 226 of 226 passed.
- libremidi's own unit tests with its CMake on Windows (MSVC, header-only, live virtual tests off),
  2026-12-10: 17 of 18 passed, 1 skipped (`winmidi_virtual_metadata_test`), 0 failed.
- `git grep open_virtual_port Source/Libremidi4UE` finds only comments: the two that forbid it
  (`LibremidiInput.cpp`, `LibremidiOutput.cpp`) and two in `LibremidiChainEquivalenceTest.cpp` that
  describe the chain's virtual input (D14); no call.
- Before this branch is pushed: `git ls-remote --tags origin` on the fork lists
  `libremidi4ue-pin-20261209` at `7c90e29` (decision 5).
- verify (`Invoke-Verify.ps1 -Git Plugins/Libremidi4UE`): run on the head of this change before it is pushed; the result is in the pull request body (recording it here would change the verified tree).

Owed after the merge (not results of this record; each is tracked where named):

- The Mac compile of the new pin, by the Mac gate after the merge: the gate pulls the default branch,
  so it cannot build the pin earlier. Compile only (Q6); libremidi's tests are not run on the Mac.
- The device walk on the new pin (Erae 2, Midi Fighter Twister, Push 3), by the owner and Claude:
  backlog row "Owner device walk on the Preview 15 runtime".
- The one-time re-bind of the stale Erae 2 rows by Claude: Thal ADR-0168, Thal backlog row
  "adr-0168 owed on hardware".
- All three are listed in the backlog row "Post-merge checks of the upstream-chain pin".
