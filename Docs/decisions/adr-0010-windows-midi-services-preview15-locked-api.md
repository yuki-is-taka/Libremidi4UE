---
description: The host-supplied Windows MIDI Services files move from Preview 10 (0.99.88) to the API-locked Preview 15 package (0.99.107, DLL 1.0.16.107); only the version pin of ADR-0008 changes, and the API gains IMidiApiStatics2/IsSystemProvided and loses nothing
type: decision
status: proposed
updated: 2026-12-09
amends: adr-0008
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

Chosen: move to Preview 15, because the API is locked (breaking changes are no longer permitted), the
change since Preview 10 is one addition and no removal, and the plugin's code compiles against the
metadata unchanged. This supersedes ADR-0008's version pin only; its decisions 1 to 5 (as amended by
ADR-0009) and its distribution obligations stand.

1. **Files.** `<Project>/ThirdParty/WindowsMidiServices/` takes `runtimes/win-x64/native/Windows.Devices.Midi2.dll`
   and `.pri` from the Preview 15 package into `Win64/bin`, and `ref/native/Windows.Devices.Midi2.winmd`
   (430592 bytes; Preview 10: 414720) into `metadata/`. No `.pdb`, no installer.
2. **Projection.** Regenerated in one `cppwinrt.exe` run (`C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\cppwinrt.exe`,
   C++/WinRT v2.0.250303.5, equal to the current projection's `CPPWINRT_VERSION`; inputs: the Preview 15 `Windows.Devices.Midi2.winmd`
   plus the Windows SDK 10.0.26100.0 UnionMetadata, with `-base`), including `winrt/base.h`, per the Libremidi4UE README rule.
   The run emits the whole SDK projection (1434 files); the host set keeps the 165 files the Preview 10 set holds (same
   scope: Midi2 plus its Foundation/Devices/Storage dependency closure; `WindowsMidiServicesAppSdkComExtensions.h` is not generated and carries over).
   Diff against the Preview 10 set after CRLF normalisation: every file present in both; `base.h` identical; only 25 files
   differ: 20 in the Midi2 namespaces (`Windows.Devices.Midi2`, `.Transports.Bluetooth/Network/Rtp`, `.Utilities.Sequencing`, with their
   `impl/*.0-2.h`) and 5 dependency headers (`impl/Windows.ApplicationModel.Background.0-2.h`, `impl/Windows.Devices.Sms.0-1.h`); `Windows.Devices.Midi2.h` differs by 35 lines, all `IMidiApiStatics2`/`IsSystemProvided`. The Bluetooth, Network, Rtp
   and Sequencing headers changed more (transport/sequencer surface, not used by the wrapper; see delta below). A partial
   regeneration is not allowed.
3. **API delta since Preview 10.** One addition: `MidiApi.IsSystemProvided()` on the new interface
   `IMidiApiStatics2` (present in the Preview 15 winmd, absent in the Preview 10 winmd). It returns true
   when the app uses the copy in the Windows system folder, false for an app-local copy, and never throws
   (false if it cannot tell). No removals; `MidiApi`'s existing interface is unchanged. Behavior change:
   `MidiResourceListEntry` applies each resource's own defaults in `FromJson` and the resource-name
   constructor (not used by this plugin; confirm by grep). Preview 15 adds a `MidiSequencePlayer` speed
   range change (0.1 to 4.0), also not used.
4. **Go-live terms, as Microsoft states them** (Preview 11 notes, still applying to Preview 15; "the
   Developer permitted use and Go-live agreement in the Preview 11 release notes still apply"):
   distribution is optional; the distributor must have a mechanism to update the app to remove the
   binaries once they are in-box, keep up with later previews, tell customers a preview API is used until
   it is removed from the product, not ship the API below Windows 11 25H2, file bugs and help debug, and
   contact customers about a new app version when the 1.0 WinRT API is in Windows. **No day count appears
   in the release notes.** ADR-0008's "within 90 days of the in-box release" has no source in them; this
   ADR replaces it with the event-based terms above. (The obligation is to remove, tied to the in-box
   event, with no stated deadline; the 90-day figure must not be cited as Microsoft's.)

### Consequences

- Good: the host runs the shipping API surface.
- Good: no source change in the plugin; this ADR lands with the host-file change only. Logging IsSystemProvided() at startup is a possible later, separate change and is not decided here.
- Accept: hosts must replace their Preview 10 files and the whole projection set at once.
- Accept: the package source (`Tools` DLL copy) must not be built against or copied; only the NuGet
  runtime DLL is used.
- Rejected staying on Preview 10: it keeps a pre-lock ABI with no stated benefit.

### Confirmation

Checks to be run (none has been run at the time of writing):

- `VERSION.txt` names `0.99.107-preview.15`, DLL file version 1.0.16.107, cppwinrt 2.0.250303.5.
- `winrt/base.h` `CPPWINRT_VERSION` is `"2.0.250303.5"` and generated headers carry the same string.
- Build and tests of the plugin against the new host files through the verify skill.
- The WinMIDI backend smoke on Windows 11 25H2 or later, if one exists in the repo; otherwise a device walk by the owner.
- `grep -r "MidiResourceListEntry\|MidiSequencePlayer"` in plugin sources returns no use.

### Pin note

The Tools release is tagged `inbox-preview-16` (12-07, Tools 0.99.108, "no API or transport changes since Preview 15"), while the API package is
`0.99.107-preview.15`. The pin is therefore "API 0.99.107-preview.15 (locked), current as of Preview 16"; no Preview 16 API files exist to take.

### Grep result (wrapper sources incl. libremidi submodule)

`MidiSequencePlayer`, `MidiResourceListEntry`, `MidiCapabilityInquirySession`, Bluetooth Protocol: no use in `Plugins/Libremidi4UE/Source` (2026-12-09).
