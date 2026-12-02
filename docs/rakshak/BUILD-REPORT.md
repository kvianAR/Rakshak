# Rakshak 0.1.3v build report

The release uses the KDE Connect `v26.08.3` source checkpoint (`69ecd8e5cb07b37d49d696419049f3962d918057`) and includes built-in private networking from `d69c4b9`. KDE Connect’s original protocol, pairing, certificates, UI components, and plugin architecture form the base. The installed Intel KDE Connect reference was inspected with REA. The release binaries target Apple Silicon. Version 0.1.3v saves Manual peers through the daemon, confirms the save in Settings, and displays the current tailnet and saved peer addresses that are missing from its peer list. [Source and REA baseline](BASELINE.md)

## Release checks

| Item | Result |
|---|---|
| Target | macOS 14.4+ on Apple Silicon, arm64 |
| Build | Qt/KDE app and Go helper compiled with KDE Craft. The upstream test executables were built. |
| Go helper | `go vet ./...` passed. Packaged module metadata identifies official Tailscale `v1.106.3`. The original inspection of this helper used REA evidence `ev_dd8b8160825b6ea2b69e26280d67d4d846f540d69c0413c492a113593bae62c1`. |
| Bundle and image | Strict ad-hoc signing checks passed on the standalone app and the app inside the DMG. The DMG passed `hdiutil verify`. |
| Runtime QA | User-run app launch, two-Mac tests, Android mobile-data compatibility, permission checks, and performance measurements are pending. |

Both downloads contain the same Rakshak release with the embedded network helper. The app ZIP preserves the macOS bundle. The DMG contains the app and an Applications link. SHA-256 checksums accompany both assets. Developer ID signing, Apple notarization, and Intel packaging are outside the scope of this build. [Download release](https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/tag/v0.1.3)

## Scope and remaining verification

- On Mac, the official Tailscale SDK runs in the bundled helper. Initial browser approval and the tailnet’s device policy apply. Built-in mode currently uses tailnet IPv4.
- File and clipboard, remote input, and screen sessions always require KDE Connect pairing. Verify these on both Macs, then run the phone matrix for stock KDE Connect.
- Screen sharing supports 480p, 720p, and 1080p at 15 or 30 FPS. It uses bounded JPEG frames and can drop frames under backpressure. Measure actual throughput and latency on the target Macs.
- Validate Keychain and device settings migration with an existing KDE Connect profile. Run one of the two apps at a time because they share the profile and service identifiers.

[Manual test matrix](MANUAL-QA.md) · [Architecture](ARCHITECTURE.md) · [Install and build](RELEASE.md)
