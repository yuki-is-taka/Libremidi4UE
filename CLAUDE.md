# Libremidi4UE

Cross-platform MIDI 1.0 / MIDI 2.0 (UMP) for Unreal Engine, wrapping libremidi. Used by Thal's ThalMidi as the MIDI backend.

Git-managed (independent repo). Use `git`, not `p4`. Contains the libremidi submodule at `Source/ThirdParty/libremidi/libremidi`, pinned from the owner's fork named in `.gitmodules` (upstream `celtera/libremidi` plus carried fixes; branch `libremidi4ue`, immutable `libremidi4ue-pin-*` tags; ADR-0003). Never modify the submodule checkout: libremidi fixes go on topic branches in a separate fork clone, and every pinned SHA gets its pin tag pushed before the pin commit. Never open upstream PRs/issues — the owner files them. Local commits on your own feature branch are allowed. Pushing a feature branch and opening a PR need no approval (the pre-push hook refuses `main`, force pushes and branch deletion, and requires a passing verify stamp). `main` moves only through a PR merged by the merge gate, or by the owner; a PR that moves the submodule pin or changes `.gitmodules` is always the owner's (gate exit 5), and so is one that deletes files (by rule: the gate does not detect it). Landing procedure: root `CLAUDE.md`, "Landing a change".

## Notes
- Settings use `ULibremidiSettings` (UDeveloperSettings) — this plugin does not follow Thal's subsystem-as-config pattern.
- The non-obvious core is port identity / reconnection: `ContainerId`/`DeviceId` grouping and `FLibremidiPortInfo::FindClosestPort` (weighted re-match across hotplug). See README.

## Documentation
Read [`Docs/INDEX.md`](Docs/INDEX.md) before non-trivial work. Decisions (immutable): `Docs/decisions/`. This repo follows the project doc-system convention.
