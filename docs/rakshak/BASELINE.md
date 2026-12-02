# REA baseline

The installed artifact was `/Applications/KDE Connect.app`, bundle ID `org.kde.kdeconnect`, display version `26.3.70`, with an x86_64 Mach-O launcher. The original custom source was unavailable locally. This project uses the official upstream source at KDE Connect tag `v26.08.3`, commit `69ecd8e5cb07b37d49d696419049f3962d918057`, on `codex/rakshak-0.1.1`. The official source revision is newer than the installed binary's version. This is a source-based fork and static inspection of the shipped reference.

| REA observation | Evidence |
|---|---|
| Bundle identity, icon, runtime entries | `ev_94dde210d1df4b3e0c2abae2e2f6b1caa3281e2f8e618ab47024713dfd5584fa` |
| Launcher Mach-O and x86_64 architecture | `ev_addb065efe92b0f8c3e605d2ad1beab7a4891d4037ef8935dd6e06be03124c4e` |
| Installed bundle signature | `ev_4f12d66011871f0b90699d0e8745be7157f282edc7ab3936746d93a294e0bd7b` |
| Daemon and core dependencies | `ev_fe5f7e10ae41b4fea0d8f87f7663d93c75bbd99ec667ca9077ad234972348231`, `ev_24d1a38b8cdccee52f45d80a5c4e7a9abd9a73bba7e8a14afa23ee9edc547009` |
| Clipboard, mousepad and remote keyboard plugins | `ev_e7a0d254725509fae8db7506c7d68378945ca5d80e49c3bfbb8d965f55f2ee70`, `ev_3c1d3ff2360b8319a9b71918a4358ec9a4c3fbbf6fd5ada4ea6f2183c64f87a9`, `ev_b9e377a260ec120a4a28dd1ce7d47acffb957848d273c0823b9f8d8a334c456f` |
| Virtual monitor plugin | `ev_0579e3ada2394a4b1aae879c10e9e023a14b1b30c74b408909636533084e7f34` |

The installed bundle uses Qt, KDE Frameworks, KDE Connect's core library, a launcher and a separate daemon. Its files include battery, share, notifications, clipboard, remote input and virtual monitor plugins. Plugin presence only establishes packaging. The installed binary and new build were kept separate. App launch, on-wire compatibility, security permissions, and physical-device behaviour are reserved for the manual QA matrix.

## Phase review

| Phase | Work and static review |
|---|---|
| 1 | Identify the artifact and immutable upstream checkpoint. Preserve REA evidence and the official KDE source history reference. |
| 2 | Add orange NST-derived artwork and version metadata. Review plist structure, icon sizes, bundle ID, and staging path. |
| 3 | Preserve protocol v8 and certificate pairing. Bound newline framing, validate payload ports and pairing before payload connections, and remove packet bodies from generic diagnostics. |
| 4 | Route locally attached peers and Tailnet peers via LAN/Private/Auto settings. Review source filters, identity handshake, routing priority, DNS result restrictions, reconnect and duplicate links. |
| 5 | Preserve KDE-compatible text packets and add clipboard switches, sensitive markers, size validation, efficient pasteboard change tracking and loop suppression. |
| 6 | Require receiving Mac's explicit keyboard and mouse settings and Accessibility permission. Review mixed packets, event rates, held input cleanup, and the menu stop action. |
| 7 | Negotiate a Mac-only screen protocol, explicit per-session consent, bounded frames, Screen Recording, heartbeat, and viewing controls. |
| 8 | Integrate menu bar operations, Keychain access, a private D-Bus runtime directory, and connection controls. Review configuration compatibility and disconnect cleanup. |
| 9 | Compile the fork, package it, inspect the bundle, and hand off device and performance verification. See the build report alongside the deliverables for results. |
