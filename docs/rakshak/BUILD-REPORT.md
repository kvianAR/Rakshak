# Rakshak 0.1.6v build report

The release is based on KDE Connect `v26.08.3` (`69ecd8e5cb07b37d49d696419049f3962d918057`) with built-in private networking from `d69c4b9`. KDE Connect provides the protocol, pairing, certificates, UI components and plugin architecture. The installed Intel KDE Connect reference was inspected with REA. The Rakshak release targets Apple Silicon. [Source and REA baseline](BASELINE.md)

## Changes in 0.1.6v

- The release exporter refuses a staged bundle with known development artifacts or device state. The shipped Tailscale helper omits Go linker symbols and DWARF debug data.
- The UI and device features carry forward from 0.1.5v. The bundle identifier is the same for upgrades. Settings shows **Version 0.1.6v** and **Updates and downloads coming soon** as plain text.
- The downloadable asset is a single DMG. It installs or replaces `Rakshak.app` in Applications. The development Mac keeps the DMG in `Desktop/REA 1.2/rakshak-release`. [GitHub release](https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/tag/v0.1.6)

## Release checks

| Item | Result |
|---|---|
| Target | macOS 14.4+ on Apple Silicon, arm64 |
| Build | Qt/KDE app and Go helper compiled with KDE Craft. The upstream test executables were built. |
| Go helper | `go vet ./...` passed. Packaged module metadata identifies official Tailscale `v1.106.3`. The original inspection of this helper used REA evidence `ev_dd8b8160825b6ea2b69e26280d67d4d846f540d69c0413c492a113593bae62c1`. |
| Export guard | Rejected staged workspace metadata, debug bundles, environment files, and simulated pairing and tailnet state. |
| Bundle and image | The final DMG passed `hdiutil verify` and its mounted app passed strict ad-hoc signature verification. The mounted bundles for 0.1.5v and 0.1.6v had the same file paths. The new ARM64 helper ran with the same command-line options and had no DWARF section. |
| GitHub asset | The private `v0.1.6` release publishes `Rakshak-0.1.6.dmg`. The release notes include its SHA-256. |
| Background operation | Source review confirmed that the indicator and daemon are separate from the main window. The menu bar **Quit** action requests shutdown of both the GUI and daemon. Window-close and Quit clipboard behavior is covered by the two-Mac manual run. |
| Runtime QA | Manual startup, Settings and welcome screen checks, cross-network clipboard tests, Android mobile-data compatibility, permissions and performance measurements remain pending. |

The DMG contains Rakshak.app, its embedded network helper and an Applications shortcut. This release uses ad-hoc signing. [Download and checksum](https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/tag/v0.1.6)

## Scope and remaining verification

- On Mac, the official Tailscale SDK runs in the bundled helper. Initial browser approval and the tailnet’s device policy apply. Built-in mode currently uses tailnet IPv4.
- File and clipboard, remote input, and screen sessions always require KDE Connect pairing. Verify these on both Macs, then run the phone matrix for stock KDE Connect.
- Screen sharing supports 480p, 720p, and 1080p at 15 or 30 FPS. It uses bounded JPEG frames and can drop frames under backpressure. Measure actual throughput and latency on the target Macs.
- Validate Keychain and device settings migration with an existing KDE Connect profile. Run one of the two apps at a time because they share the profile and service identifiers.

[Manual test matrix](MANUAL-QA.md) · [Architecture](ARCHITECTURE.md) · [Install and build](RELEASE.md)
