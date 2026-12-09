# Rakshak 0.1.10v audit and build report

Rakshak extends KDE Connect `v26.08.3` and keeps its LAN transport, device pairing, built-in Tailscale, and existing plugins. The build targets Apple Silicon Macs running macOS 14.4 or later. [Source and REA baseline](BASELINE.md)

## 0.1.9v audit fixes

| Finding | Fix in 0.1.10v |
| --- | --- |
| A relay socket waiting for the other device did not read WebSocket control messages or promptly release its slot on disconnect. | Read frames while waiting for the peer and release the slot as soon as that connection closes. Run the client heartbeat independently of clipboard event processing. |
| The LAN and Tailscale image upload path handed an already-open buffer to the upload job, and failed or rejected downloads left temporary directories behind. | Close the PNG encoder before the upload job opens the buffer for reading. Tie temporary storage to the transfer and retain it only when the clipboard holds a file reference. |
| Startup could classify a pre-existing macOS clipboard item as a fresh copy after the offline queue subscribed. | Initialize the clipboard listener before attaching observers. |
| Recovery registration could return before opening macOS approval settings. The Settings button could also submit overlapping requests. | Handle pending approval, add a cancel action, and disable recovery controls while a request is in flight. |

The relay server and clients use compatible WebSocket frames. Restart or redeploy the 0.1.10 relay executable on a self-hosted server to pick up the server-side waiting-room fixes.

## Changes in 0.1.9v

- Settings organizes existing actions under **General**, **Network**, **Clipboard**, and **Background**.
- A user-approved macOS LaunchAgent allows crash recovery of the menu bar process. Rakshak also retains its child daemon and network-helper recovery paths and uses a single-session lock.
- Internet Relay can retain one offline text item encrypted locally for up to 24 hours. Users can copy it locally or send it after reconnecting.
- The exporter accepts an optional Developer ID identity and notarization profile for an administrator-managed deployment. This local build uses ad-hoc signing.

## Background operation

- The Mac menu bar icon starts visible and can be hidden for the current session. Opening Rakshak again from Applications opens the window.
- The window close and **Quit Window** actions leave the background process running. **Settings → Background → Stop Rakshak** closes the window and stops background network processes.
- The menu bar process supervises the communication daemon with bounded retry delays. Enabled relay and Tailscale client helpers retry on unexpected exit. Explicitly stopping Rakshak or disconnecting either network cancels the corresponding restart path.

## Internet Relay

- Rakshak adds an independent relay pairing for two Macs. Both apps connect outbound to the same HTTPS relay. The server forwards encrypted WebSocket frames and keeps no offline clipboard queue.
- The invitation expires after five minutes. Both clients authenticate their key exchange with the invitation, compare the derived verification code, and approve before enabling clipboard traffic. Approved clients derive a separate pairing key from the X25519 exchange and store that key in the Mac’s Keychain. Clipboard frames use AES-256-GCM with separate send and receive keys and ordered counters.
- Relay clipboard accepts UTF-8 text up to 1 MiB and encoded images up to 8 MiB. Copied screenshots use the regular clipboard path. **Auto-send screenshots** is off initially and processes new macOS-tagged files in the configured screenshot folder when enabled.
- The KDE Connect clipboard path carries a marker for Rakshak image payloads. Updated peers can put image data directly on the clipboard. Older peers retain their existing file handling. Clipboard writes from paired peers are suppressed from echoing back.
- The DMG contains both the new relay executable and the existing Tailscale helper. The app bundle identifier carries forward from 0.1.6v. A public HTTPS endpoint must be configured before testing two distinct networks. [Server and pairing setup](RELEASE.md#internet-relay)

## Checks

| Check | Status |
| --- | --- |
| Relay protocol | Go race-enabled tests exercised two clients against an HTTPS test relay, both approvals, text and image payloads, and reconnect. A protocol test rejected a mismatched invitation, tampered ciphertext and replay. |
| macOS build | Compiled with KDE Craft for arm64. |
| Offline queue | A local fixture verified atomic replacement of the saved item, Unicode round-trip, ciphertext storage, and rejection with a wrong key or modified ciphertext. |
| Relay regression | The 0.1.9v bundled server timed out on a waiting-room heartbeat. The updated relay tests cover heartbeat and slot cleanup along with pairing, transfer and reconnect. `go vet` and three race-enabled runs passed. |
| Installer | The 0.1.10 DMG passed integrity and strict app-signature checks. The mounted app contains both ARM64 network helpers, the updated Settings resources and all 9,463 paths from the 0.1.9 bundle. |
| Availability | The installer is in the shared release folder and the private GitHub release. Internet Relay requires a reachable HTTPS server configured by the user. [GitHub release](https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/tag/v0.1.10) |
| Device QA | Window quit, hide and reopen, explicit stop, service recovery and two-Mac clipboard checks are pending. [Manual test matrix](MANUAL-QA.md) |

[Architecture](ARCHITECTURE.md) · [Install and build](RELEASE.md)
