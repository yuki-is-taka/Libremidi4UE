---
description: The host-supplied Windows MIDI Services files move from Preview 10 (0.99.88) to the API-locked Preview 15 package (0.99.107, DLL 1.0.16.107); the version pin of ADR-0008 and the 90-day term of ADR-0008 and ADR-0009 are amended, and the API gains additions since Preview 10 and loses nothing
type: decision
status: accepted
updated: 2026-12-09
amends: adr-0008, adr-0009
---

# ADR-0010: Move the host-supplied Windows MIDI Services files from Preview 10 to the locked Preview 15 API

## Context and problem statement

[ADR-0008](adr-0008-windows-midi-services-preview10-host-supplied.md) pins the host-supplied
`Windows.Devices.Midi2` files to Preview 10 (`inbox-preview-10`, nupkg `0.99.88-preview.10`, DLL
1.0.16.0); [ADR-0009](adr-0009-in-box-windows-midi-services-baseline.md) made that port the baseline.
Microsoft's `inbox-preview-15` release (API package `0.99.107-preview.15`, DLL file version
1.0.16.107) states "This release locks the API and the transports for shipping in Windows" and
"Its ABI is locked". Should the host files stay on Preview 10 or move to the locked build?

## Considered options

- Stay on Preview 10 until the API ships in-box.
- Move the host-supplied files to the Preview 15 package; ADR-0008/0009 otherwise unchanged.

## Decision outcome

Chosen: move to Preview 15, because the API is locked (breaking changes are no longer permitted) and
the change since Preview 10 is additions only, no removal (see the API delta below). This amends
[ADR-0008](adr-0008-windows-midi-services-preview10-host-supplied.md) (its version pin and its 90-day
term) and [ADR-0009](adr-0009-in-box-windows-midi-services-baseline.md) (its decision 1, which names the
Preview 10 pin, and its decision 5, which repeats the 90-day term). The rest of both ADRs and the
distribution obligations of ADR-0008 stand, with one exception it does not settle: the date fallback ADR-0008 carries (2027-01-15, as corrected by [ADR-0006](adr-0006-date-fallback-rationale-corrected.md); see the backlog) took its source from Preview 9's distribution window, which Preview 10's notes replaced ("These replace in whole the previous preview distribution terms"). Under the current terms (Preview 11 onward) that date is unsourced. ADR-0010 does NOT decide it; it is left for a later ADR (backlog row "Decide the date fallback ...").

1. **Files.** `<Project>/ThirdParty/WindowsMidiServices/` takes `runtimes/win-x64/native/Windows.Devices.Midi2.dll`
   and `.pri` from the Preview 15 package into `Win64/bin`, and `ref/native/Windows.Devices.Midi2.winmd`
   (430592 bytes; Preview 10: 414720) into `metadata/`. No `.pdb`, no installer.
2. **Projection.** Regenerated in one `cppwinrt.exe` run (`C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\cppwinrt.exe`,
   C++/WinRT v2.0.250303.5, equal to the current projection's `CPPWINRT_VERSION`), including `winrt/base.h`, per the Libremidi4UE README rule.
   The command shape is `cppwinrt.exe -in <Preview15 ref\native\Windows.Devices.Midi2.winmd> -in <Windows Kits\10\UnionMetadata\10.0.26100.0\Windows.winmd> -base -out <dir>`
   (the Preview 15 `Windows.Devices.Midi2.winmd` plus the Windows SDK 10.0.26100.0 union metadata).
   This is not the command Preview 10's set was generated with: that set used `-in sdk` (the UAP contract set). That difference is why
   5 SDK impl headers (`impl/Windows.ApplicationModel.Background.0-2.h`, `impl/Windows.Devices.Sms.0-1.h`) gain legacy
   extension-contract types (`LegacySmsApiContract` `SmsDevice` types, `AlarmApplicationManager`, `AppBroadcastTrigger`); additions only.
   The run emits the whole SDK projection (1434 files); the host set keeps the 165 generated files the Preview 10 set holds, plus the carried-over extension header (166 in all) (same
   scope: Midi2 plus its Foundation/Devices/Storage dependency closure; `WindowsMidiServicesAppSdkComExtensions.h` is not generated and carries over).
   Diff against the Preview 10 set after CRLF normalisation: every file present in both; `base.h` identical; only 25 files
   differ: 20 in the Midi2 namespaces (`Windows.Devices.Midi2`, `.Transports.Bluetooth/Network/Rtp`, `.Utilities.Sequencing`, with their
   `impl/*.0-2.h`) and the 5 dependency headers above. The only removed lines are runtime classes whose interface lists grew. The Bluetooth, Network, Rtp
   and Sequencing headers changed more (transport/sequencer surface, not used by the wrapper; see delta below). A partial
   regeneration is not allowed.
3. **API delta since Preview 10.** Additions only; no removals (the only removed lines are runtime classes whose interface lists grew).
   - Preview 11: `MidiApi.IsSystemProvided()` on the new interface `IMidiApiStatics2` (absent in the Preview 10 winmd). It returns true
     when the app uses the copy in the Windows system folder, false for an app-local copy, and never throws
     (false if it cannot tell). `MidiApi`'s existing interface is unchanged.
   - Preview 15 (contract version 2 for the namespaces below): Bluetooth incoming timing (`MidiBluetoothIncomingTiming`,
     `MidiBluetoothIncomingTimingConfig`, `IMidiBluetoothDeviceInformation2`, `IMidiBluetoothSavedDevice2`,
     `IMidiBluetoothTransportManagerStatics2`); Network MIDI 2.0 config members (`SkipInBetweenValuesToCatchUp`,
     `MidiNetworkMidi1PortGroup` and `FallbackMidi1PortGroups`, `MidiNetworkRefusedRemoteClient`, `WaitingForHostId`/`WaitingForClientId`,
     `UseHostSendSpeed`); RTP-MIDI (`MidiRtpOfflineRetention`, `OfflineRetentionSeconds`, `EndpointDeviceId`, `SkipInBetweenValuesToCatchUp`);
     `IMidiSequencePlayer2` (`PlaybackRate`, `ChaseOptions`, `TransposeSemitones` and their limits).
   - Behavior changes: `MidiResourceListEntry` applies each resource's own defaults in `FromJson` and the resource-name
     constructor (Preview 11; not used by this plugin, see the grep result below). `MidiSequencePlayer` speed range is 0.1 to 4.0
     (was 0.25 to 2.0) and `MidiCapabilityInquirySession` sends each MIDI-CI message in one call (Preview 15); both unused.
4. **Go-live terms, as Microsoft states them** (Preview 11 notes, still applying to Preview 15: "the
   Developer permitted use and Go-live agreement in the Preview 11 release notes still apply"):
   distribution is optional; the distributor must have a mechanism to update the app to remove the
   binaries once they are in-box, keep up with later previews, tell customers a preview API is used until
   it is removed from the product, not ship the API below Windows 11 25H2, file bugs and help debug, and
   contact customers about a new app version when the 1.0 WinRT API is in Windows. **The terms that cover
   Preview 15 state no day count.** The 90 days in ADR-0008 and ADR-0009 did have a source: item 4 of the
   "Previous agreement" in the Preview 10 release notes ("within 90 days of the API implementation shipping in
   Windows 11 25h2 and later"). Microsoft replaced that agreement on 2026-10-05 ("Agreement updated 2026-10-05"); ADR-0008
   (2026-10-04) was written while it applied. This ADR replaces the day count with the event-based terms above:
   the obligation is to remove the binaries once they are in-box, with no stated deadline.

### Consequences

- Good: the host runs the shipping API surface.
- Good: the Preview 11 terms that cover Preview 15 are event-based, so the 90-day clock of ADR-0008 and ADR-0009 no longer applies.
- Good: no source change in the plugin; this ADR lands with the host-file change only. Logging IsSystemProvided() at startup is a possible later, separate change and is not decided here.
- Accept: hosts must replace their Preview 10 files and the whole projection set at once.
- Accept: the package source (`Tools` DLL copy) must not be built against or copied; only the NuGet
  runtime DLL is used.
- Rejected staying on Preview 10: it keeps a pre-lock ABI with no stated benefit.

### Confirmation

The checks are listed here and their results are recorded before landing. Checks:

- `VERSION.txt` names `0.99.107-preview.15`, DLL file version 1.0.16.107, cppwinrt 2.0.250303.5.
- `winrt/base.h` `CPPWINRT_VERSION` is `"2.0.250303.5"` and generated headers carry the same string.
- Build and tests of the plugin against the new host files through the verify skill.
- The WinMIDI backend smoke on Windows 11 25H2 or later, if one exists in the repo; otherwise a device walk by the owner.
- `grep -r "MidiResourceListEntry\|MidiSequencePlayer"` in plugin sources returns no use.

Results (2026-12-09, FLAGSHIP, Windows 11 build 26300.10248, where the API is not in-box, so activation uses the app-local copy):

- `VERSION.txt` and the version strings: as listed; every generated top-level header and `winrt/base.h` assert `2.0.250303.5`
  (pre-landing review of root change 660).
- Build and tests: `Invoke-Verify.ps1 -Change 660` PASS for root change 660's content (builds `MABOROSHIEditor` and `MABOROSHI`;
  automation tests Thal, PortraitOfImpulse and Libremidi4UE). The headless test run loaded the new runtime and started the observer:
  `LogLibremidi4UE: Preloaded Windows MIDI Services runtime from '.../ThirdParty/WindowsMidiServices/Win64/bin/Windows.Devices.Midi2.dll'`
  and `Libremidi4UE observer started: API=Windows MIDI Services Inputs=5 Outputs=5`, with no `StartObserver failed`.
- WinMIDI backend smoke: none exists in the repo. The plugin's only automation test (`Timestamp.TicksToNs`) does not call Midi2, so
  opening ports, sending and receiving, and the raw COM path (`IMidiEndpointConnectionRaw`) are not run; they are left to an owner
  device walk (backlog row "Owner device walk on the Preview 15 runtime").
- The grep returns no use, the libremidi submodule included.

### Pin note

The Tools release is tagged `inbox-preview-16` (12-07, Tools 0.99.108, "no API or transport changes since Preview 15"), while the API package is
`0.99.107-preview.15`. The pin is therefore "API 0.99.107-preview.15 (locked), current as of Preview 16"; no Preview 16 API files exist to take.

### Grep result (wrapper sources incl. libremidi submodule)

Pattern run (2026-12-09): `git grep -n -E "MidiSequencePlayer|MidiResourceListEntry|MidiCapabilityInquirySession|MidiBluetooth"` in the plugin repo and, read-only, `git -C Source/ThirdParty/libremidi/libremidi grep -n -E` with the same pattern. Result: no use in `Source` nor in the libremidi submodule (the only hits in the plugin repo are this ADR's own text).
