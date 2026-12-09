---
description: Evidence for ADR-0011 - the fork units dropped for upstream PR chain #289-#293, their ported assertions and accepted differences (D1-D13), the fork equality gate, the _i.c provenance, the 2026-12-09 enumeration spike, and what the chain's PR bodies say was not verified
type: audit
status: point-in-time record (2026-12-10); results of the checks not yet run are added before the pull request lands
updated: 2026-12-10
---

# Audit: libremidi upstream chain #289-#293 replaces the fork units (2026-12)

Decision: [ADR-0011](decisions/adr-0011-libremidi-upstream-chain-289-293.md). Working papers (not in any
repository; kept on the working machine under `Workspace\Temp\libremidi-chain\`): the plan (`plan-r3.md`,
three review rounds), the survey (`survey.md`), the five PR bodies as fetched (`prbodies.txt`), the spike
(`spike\`). Everything a reader needs from them is restated here.

## 1. What is pinned

| Item | SHA |
|---|---|
| upstream `master` | `01d8ad5` |
| PR #289 head (runtime package, backend selection) | `39d5e4d` |
| PR #290 head (endpoint + group + direction ports) | `8be6db6` |
| PR #291 head (shared connection per endpoint, replug) | `16d9971` |
| PR #292 head (batched sends, truncation in every backend) | `d3bb15c` |
| PR #293 head (draft: virtual endpoints; contains #289-#292) | `2a193a4` |
| reference branch `libremidi4ue-ref` = `master` + `--no-ff` merge of #293 | `b207b23` |
| integration tip `libremidi4ue-next` (first parent `0496dcd`, second `b207b23`) | `7c90e29`, tree `e30267e` |

Equality gate (run 2026-12-10, fork clone, local branches; nothing pushed):
`git diff --exit-code libremidi4ue-next libremidi4ue-ref -- . ':!LIBREMIDI4UE.md'` exit 0;
`git ls-tree -r libremidi4ue-next --name-only | grep -c ump_batch` = 0;
`git merge-base --is-ancestor` of `upstream/master`, `upstream-pr/293` and `0496dcd` against `libremidi4ue-next`: all 0.
It is run again immediately before the push and the tag.

## 2. Dropped fork units and where their assertions went

The fork's tests are not carried as a fork commit (a test-only commit would break the equality gate and
stay a fork delta for a dropped unit). Their assertions are ported to Libremidi4UE automation tests in
`Source/Libremidi4UE/Private/Tests/LibremidiChainEquivalenceTest.cpp`, run on every verify. The input
dispatch tests drive `next_ump_group_run` and `midi2::input_state_machine` the way
`winmidi/session.hpp` receive() does at the pin (restated in the test; re-compared on every pin bump).

| Fork commits | Unit | Verdict | Ported to |
|---|---|---|---|
| `9b7368b` | cherry-pick of upstream `f139d62` | dropped: patch-equivalent in upstream (`git cherry` `-`) | nothing to port |
| `7681302` | tests: UMP span bounds | dropped; memory-safety intent kept | `ChainEquivalence.StreamBounds` (D6, D7) |
| `b698e1d` + `5159334` | (q) cmidi2 SysEx7 bound | dropped (owner, Q3) | `ChainEquivalence.Cmidi2SysexBounds` (D9; count clamp not executed, D13) |
| `7df360f` + `a3ad076` | (p) SysEx7 reassembly for a MIDI 1 user | dropped (owner, Q3); upstream `ump_to_midi1_stream<4096>` | `ChainEquivalence.Midi1SysexReassembly` (D10-D13) |
| `af33879`, `312ae76`, `c72886e`, `eb8a2ed`, `644c353` | (g)/(b) batch dispatch | dropped; #284 run-wise delivery + #290 one group per port | `ChainEquivalence.InputDispatch` (D1-D5) |
| `d392388` + `8137029` | (d) output group stamp (interim) | dropped; #290 keeps explicit UMP groups | `ChainEquivalence.OutputGroup` (D8) |
| `488bb98` + `0496dcd` | in-box port (Preview 10) | dropped; replaced by #289 (owner) | wrapper identity tests `PortIdentity.*` |
| `6a572eb` | integration notes | rewritten (`LIBREMIDI4UE.md`) | n/a |

## 3. Accepted differences

Each is asserted as the chain's behaviour in the test named, and was accepted by the owner's decision to
take the chain whole and drop both SysEx units (ADR-0011).

| Id | Difference (fork -> chain) | Reachable from Libremidi4UE / Thal? | Test |
|---|---|---|---|
| D1 | `on_raw_data` once per message -> once per contiguous run of the port's group | raw handler only logs | InputDispatch |
| D2 | a port accepts its block's group range -> a port is one group; a block spanning n groups is n ports | identity change, handled by the consumer | InputDispatch |
| D3 | NOOP padding skipped on every port -> delivered as Utility messages on an unfiltered (virtual) port unless `ignore_timing` | no: no virtual ports (ADR-0011 decision 3) | InputDispatch |
| D4 | the dispatch walk stopped on a message size of 0 -> no such guard; every message type has a non-zero size | no (size table is total) | InputDispatch |
| D5 | Relative: first message of a batch carries the delta, the rest 0; Custom: called per message -> both once per service callback, every message carries the result | Thal uses Absolute | InputDispatch |
| D6 | `on_bytes` with a span of several packets copied the first four words as one message -> walks per packet (#284) | no | StreamBounds |
| D7 | `segment_ump_stream` returned no error on a cut-short packet -> returns `bad_message` after sending the complete packets before it (#292) | a malformed send now reports an error | StreamBounds |
| D8 | output UMP outside the port's block re-stamped to the block's first group -> sent with its own group (#290) | yes: Thal stamps the port's group at its single send choke point (Thal change, lands before the pin bump) | OutputGroup |
| D9 | cmidi2 `midi2_to_midi1::convert` converted up to 1024 SysEx data bytes -> refuses from 1021 (guard `idx + 6 > 1024`) | no: no caller of `midi2_to_midi1::convert` with multi-packet SysEx in libremidi's paths, Libremidi4UE or Thal (`midi_in.cpp` diverts SysEx7 to `ump_to_midi1_stream`; output uses `midi2_to_midi1_assembler<4096>`) | Cmidi2SysexBounds |
| D10 | reassembled SysEx carried the Start packet's timestamp -> the End packet's | only a MIDI 1 reader of a UMP backend (Blueprint Midi1 protocol option); Thal opens every port as MIDI 2 | Midi1SysexReassembly |
| D11 | SysEx cap 1 MiB per group -> 4096 bytes, F0 and F7 included (also bounded by `sysex_max_size`) | as D10 | Midi1SysexReassembly |
| D12 | one SysEx in flight per group -> one in flight in total; interleaved groups lose one | as D10 | Midi1SysexReassembly |
| D13 | a SysEx7 count above 6 clamped to 6 -> the reassembly path drops the message; cmidi2's buffered `convert` path does not clamp (reads and writes past the packet's six bytes; not executed by any test) | as D9 for `convert`; as D10 for reassembly | Midi1SysexReassembly; backlog row for the cmidi2 clamp |

## 4. `WindowsMidiServicesAppSdkComExtensions_i.c` provenance

Source: Microsoft `Windows.Devices.Midi2` NuGet package `0.99.107-preview.15`
(`Windows.Devices.Midi2.0.99.107-preview.15.nupkg`), `build/native/include/WindowsMidiServicesAppSdkComExtensions_i.c`,
2035 bytes, sha256 `a57029168ad9d6eea46f08af9c5168aee928299baeb8ab1778f00d87f07f1609`; three `MIDL_DEFINE_GUID`
lines (LIBID and the IIDs of `IMidiEndpointConnectionMessagesReceivedCallback` and `IMidiEndpointConnectionRaw`),
MIDL 8.01.0628. The `.h` the host already carries equals the package's: sha256
`e5cca0031a124c8ceb77d705fe8df2eedcf669331fd0cdbceacd053d852be0c6`. The chain references both IIDs as
link-time symbols (`winmidi/session.hpp`) and includes the `_i.c` from `winmidi/com.hpp`. The p4 copy
(root `ThirdParty/WindowsMidiServices/Win64/include/`) must hash equal to the package's; that check is
recorded with the p4 change.

## 5. Spike, 2026-12-09 (FLAGSHIP, Windows 11 build 26300)

A scratch console tool (not in any repository; sources `dump_chain.cpp` sha256 `f7114225...8ef8c3`,
`dump_pin.cpp` `b10181a8...f8cba9`, `spike_common.hpp` `a3e77095...dc2aaf2679`; built with MSVC 14.44,
SDK 10.0.26100.0, C++20, `/EHsc`, the defines and include order of `libremidi.Build.cs`) enumerated every
Windows MIDI Services endpoint with the chain's observer (`7c90e29`'s headers, from `upstream-pr/293`) and
with the current pin, once with no controller attached and once each with the Erae 2, the Midi Fighter
Twister and the Push 3. It opens no port and sends nothing.

- **Runtime gate (#289).** OS build 26300 passes the 26200 floor. The OS does not register `MidiApi`
  (activation returns `0x80040154`), so before the preload `runtime_available()` is false; after preloading
  `Windows.Devices.Midi2.dll` by full path from the host's `Win64/bin` (as `StartupModule` does) both
  `runtime_available()` and `service_available()` are true. The pin's observer also starts (UMP APIs
  `winmidi, raw_io_ump, dummy`). The premise of ADR-0008 decisions 2-3 holds for the chain.
- **Port counts.** Chain and pin list the same number of ports in every run (none: 5 in / 5 out; Twister:
  6/6; Erae: 7/7; Push 3: 9/9), before and after function-block discovery settled (31-35 ms). Every
  hardware endpoint seen reported `declared_fbs=0`, so the chain used group terminal blocks in all runs
  and the names did not change between "before" and "after" discovery.
- **Identity shift.** Every port moves from `client=0`, `port=<terminal block number>` to `client=-1`,
  `port=<group>`. The PortId Thal derives (`in:|out:` + endpoint id + `:` + `port`) changes for every port:
  Twister in `:2 -> :0`, out `:1 -> :0`; Push 3 in `:4/:5/:6 -> :0/:1/:2`, out `:1/:2/:3 -> :0/:1/:2`.
  For the Push 3 the old out `:2` (User port) equals the new out `:2` (External port, group 2): a saved
  PortId trusted across the change would bind the wrong block.
- **Names.** `PortName` stays the block name; `DisplayName` changes from `<block> <number>` to
  `<device> (Group n, <block>)`. Direction + device + port name is unique per port for the Twister and the
  Push 3 (Live / User / External on groups 0 / 1 / 2).
- **Erae 2.** The endpoint (`midiu_ks_17041750880277930660_...`, MIDI 1 byte format) has four group
  terminal blocks on two groups: "Erae 2" in and out on group 0, "Erae 2 MIDI (MPE)" in and out on group 1.
  The rows saved on this machine name a different endpoint id (`midiu_ks_17666922175687520037_...`) and the
  port name "Erae 2 MIDI", which no current block has: an exact rule on device + direction + port name finds
  0 candidates (unbound, loud), and today's fuzzy path would decide by similarity (see
  `PortIdentity.FindClosestPortGroups` case (d): the MPE group scores higher). The saved Erae rows already
  failed the exact path on the current pin.
- **Saved rows.** Twister: both rows re-match uniquely by device + direction + port name. Push 3: no saved
  rows and no hosted-override rows on this machine.

Not run by the spike: opening ports, SysEx, pad input, `GetSupportedMaxMidiWordsPerTransmission`, the
`SetMessagesReceivedCallback` path (plan D2.2's I/O half), physical unplug/replug with ports open, the
30 fps Erae image load, and port churn during function-block discovery (plan D2.3). These are owner
device-walk items (backlog).

## 6. What the PR bodies say was not verified, and what was run here

| PR | Not verified upstream (PR body) | Run here |
|---|---|---|
| #289 | ARM64, older Windows versions, Legacy API mode; clang-cl Ninja module check | the runtime gate on build 26300 with the app-local Preview 15 DLL (section 5) |
| #290 | a MIDI 2 device with several function blocks; Bluetooth or network endpoints | enumeration of three MIDI 1 devices (group terminal blocks only); no device with function blocks was available |
| #291 | a physical USB unplug; recovery after a restart of the MIDI service | nothing (owner device walk) |
| #292 | a slow MIDI 1 device behind Windows MIDI Services overrun by the faster bursts; CoreMIDI verified upstream on macOS | nothing; Mac is compile-only here (owner, Q6) |
| #293 | close and reopen of virtual endpoints (draft; microsoft/MIDI#1047) | nothing; Libremidi4UE opens no virtual port (ADR-0011 decision 3); live virtual tests stay off |

## 7. Checks still to run (results added here before the pull request lands)

- libremidi's own tests with its CMake (MSVC, header-only, `LIBREMIDI_TESTS=ON`, the Preview 15 package as
  `LIBREMIDI_WINMIDI_HEADERS_ZIP`): `winmidi_groups`, `winmidi_pool`, `winmidi_raw_output`,
  `winmidi_session_registry`, `winmidi_virtual_metadata`, `backend_selection`, `ump_stream`,
  `midi_stream_decoder`, `conversion`; once more on the Mac over ssh.
- The Libremidi4UE build and automation tests (`PortIdentity.*`, `ChainEquivalence.*`) through `verify`;
  sha256 of the two new test files at that run.
- Owner device walk on the new pin.
