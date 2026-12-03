<p align="center">
  <img src="icons/macos/AppIcon.appiconset/Rakshak-256.png" width="144" height="144" alt="Orange Rakshak app icon">
</p>

<h1 align="center">Rakshak NST</h1>

<p align="center">
  <strong>Connect two Macs across Wi-Fi networks from one app.</strong>
</p>

<p align="center">
  <a href="https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/latest"><strong>Download for Apple Silicon</strong></a>
  · <a href="docs/rakshak/RELEASE.md">Setup and build</a>
  · <a href="docs/rakshak/MANUAL-QA.md">Manual QA</a>
</p>

Rakshak is a macOS fork of KDE Connect with Tailscale built in for Rakshak traffic. Share text and files, sync your system clipboard, and request to view or control a paired Mac with its owner’s permission. Use the same Wi-Fi network or connect through an authorized Tailscale tailnet.

## Get the app

Open the [latest release](https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/latest) while signed in to GitHub with access to this private repository. Download the DMG for drag-and-drop installation. The build targets **Apple Silicon Macs running macOS 14.4+** and is signed ad hoc. See the release notes for installation and signature details.

1. Quit KDE Connect or any older Rakshak instance. The apps share a device profile and services.
2. Mount the DMG and drag **Rakshak.app** into **Applications**. Select **Replace** if updating an existing copy.
3. Open **Rakshak** and choose **Open Rakshak** from its menu bar icon.

**Settings** shows the installed version and the status of in-app updates. For now, use the DMG from GitHub Releases to update the same app in Applications.

## Pair two Macs on different Wi-Fi networks

1. On both Macs, open **Settings → Private network inside Rakshak** and click **Connect private network**.
2. Click **Sign in to Tailscale**. On first setup, approve both Macs in the browser under the same tailnet. Back in Rakshak, wait for **Connected**.
3. Under **Private network device**, select the other Mac and click **Discover selected device**.
4. Open **Devices**, choose the other Mac, and compare the pairing verification shown on both devices before accepting.
5. Copy a short line on one Mac and paste it into TextEdit on the other with **⌘V**. For a deliberate private-route test, select **Private network** in **Settings → Connection → Network mode** on both Macs.

Rakshak manages the Mac connection in the app. With **Auto**, an available LAN connection can take priority. For same-Wi-Fi pairing, use **Devices → Refresh**.

## What works with each peer

| Feature | Two Rakshak Macs | Rakshak and stock KDE Connect on Android |
|---|---|---|
| Pairing, text and files | LAN or built-in private network | LAN, or private network with Android’s own Tailscale client |
| System clipboard | Bidirectional text with independent incoming and outgoing settings | Depends on Android and the installed app version. Try **Send Clipboard** where Android restricts background clipboard access |
| Remote keyboard and mouse | Independent receiving permissions and macOS Accessibility approval | Stock remote-input features where supported by the phone app |
| Screen sharing | Either Mac can request to view the other. The sharing Mac selects the display and approves each session | Available between Rakshak Macs |

For a phone on mobile data, join the same tailnet with the official Tailscale Android app. In KDE Connect, add the Rakshak Mac’s private IPv4 manually if your version offers that option. Complete KDE Connect pairing separately.

## Permissions and data

- Private networking carries Rakshak traffic. Each Mac joins as its own Tailscale node and still requires KDE Connect pairing.
- Keyboard and mouse access can be granted independently by the receiving Mac. An active session can be stopped from the device menu.
- Screen sharing starts in view-only mode and requires local approval and Screen Recording permission. The viewer can show remote controls subject to the separate input grants.
- Clipboard preferences are available globally and per device. Pasteboard protection depends on the markers supplied by the originating app.

## Verification

ARM64 compilation and packaging, the bundled Go helper’s `go vet`, app signature verification, and DMG integrity checks passed. Two-Mac testing on different Wi-Fi networks, stock Android interoperability, permission revocation, and performance measurements are scheduled in the manual checklist.

- [Build report and verification status](docs/rakshak/BUILD-REPORT.md)
- [Manual test matrix](docs/rakshak/MANUAL-QA.md)
- [Architecture](docs/rakshak/ARCHITECTURE.md)
- [REA baseline and development phases](docs/rakshak/BASELINE.md)

## Source and credits

Rakshak extends the [KDE Connect desktop source at v26.08.3](https://github.com/KDE/kdeconnect-kde/tree/v26.08.3), with existing KDE licensing and notices preserved. The macOS helper uses the [official Tailscale Go SDK](https://pkg.go.dev/tailscale.com/tsnet). The orange app icon derives from the Newton School of Technology mark. Rakshak is an independent project. [Branding and attribution](docs/rakshak/branding.md) · [Licenses](LICENSES) · [Helper third-party notices](tailnet/THIRD-PARTY-LICENSES.txt)
