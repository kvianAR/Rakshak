# Rakshak NST

<p align="center">
  <img src="docs/rakshak/images/rakshak-banner.png" alt="Rakshak, with the orange app icon. Clipboard, files and screen sharing between Apple Silicon Macs on macOS 14.4 or later.">
</p>

<p align="center">
  <a href="https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/latest"><strong>Download the macOS DMG</strong></a>
  · <a href="#connect-two-macs">Connect two Macs</a>
  · <a href="docs/rakshak/MANUAL-QA.md">Manual testing</a>
  · <a href="docs/rakshak/BUILD-REPORT.md">Build report</a>
</p>

Rakshak brings KDE Connect and built-in Tailscale together on macOS. Sync plain text, send files, or request to view a paired Mac’s screen over the same Wi-Fi or across separate networks. Use the menu bar or open Rakshak from Applications to return to the window while clipboard sync runs in the background.

## Install or update

**Rakshak 0.1.10v** supports Apple Silicon Macs running macOS 14.4 or later. Download `Rakshak-0.1.10.dmg` while signed in to GitHub with access to this private repository. The build is signed ad hoc and macOS may require approval in **Privacy & Security**. [Download DMG](https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/download/v0.1.10/Rakshak-0.1.10.dmg) · [Install guide](docs/rakshak/RELEASE.md)

1. Quit the original KDE Connect if it is running. Stop an already running Rakshak from **Settings → Background → Stop Rakshak**, or use **Quit** on a version older than 0.1.8v.
2. Open the DMG and drag **Rakshak.app** into **Applications**. For an update, choose **Replace** to keep a single installed copy.
3. Launch Rakshak from Applications, then choose **Open Rakshak** from its menu bar icon to open the main window. In **Settings → General**, check **Version 0.1.10v**.

The welcome screen uses the orange Rakshak logo. The old store shortcuts and About rows were removed. Settings shows **Updates and downloads coming soon** as plain text. Get updates from GitHub Releases or from the shared `REA 1.2/rakshak-release` folder on the development Mac.

## Connect two Macs

![Clipboard flow illustration. Mac A copies text, Rakshak sends it over the shared Tailscale tailnet to Mac B on another Wi-Fi, and the user pastes it there. Clipboard sync works in both directions.](docs/rakshak/images/clipboard-flow.png)

### Internet Relay

On two Rakshak Macs, open **Settings → Network → Internet Relay**, enter the same HTTPS relay address and pair with a one-time code. Approve the matching verification code on both Macs. Copy text or an image on one Mac and paste it on the other. Both Macs can use separate Wi-Fi networks or mobile data. The relay needs a reachable server. [Relay setup and limits](docs/rakshak/RELEASE.md#internet-relay)

### Built-in Tailscale

1. On both Macs, open **Settings → Network → Private network inside Rakshak** and choose **Connect private network**.
2. Choose **Sign in to Tailscale** and approve both Macs in the same tailnet. Return to Rakshak and wait for **Connected** on both.
3. On Mac A, choose Mac B under **Private network device**, then click **Discover selected device**. Open **Devices** and compare the pairing verification on both Macs before accepting.
4. With clipboard sync enabled on both Macs, copy a line with **⌘C** on Mac A and paste it with **⌘V** in TextEdit on Mac B. Try a fresh line in the other direction.

To check the private route explicitly, choose **Private network** under **Settings → Network → Network mode** on both Macs. **Auto** can prefer a working LAN connection. On the same Wi-Fi, use **Devices → Refresh** to discover the other Mac.

### Keep clipboard sync running

Close the window with the red **×**, press **⌘Q** while the window has focus, or choose **Quit Window** from the Rakshak menu bar icon. The background service continues syncing with awake, connected peers. To hide only the icon, clear **Show menu bar icon** in **Settings → Background**. Open **Rakshak.app** from **Applications** to return to the window. Choose **Stop Rakshak** in **Settings → Background** to end sync for this session.

Use **Launch at Login** in the menu bar to start Rakshak after signing in to macOS. Transfers depend on an awake, connected Mac and a reachable peer or relay server.

### Recovery and offline clipboard

In **Settings → Background**, enable macOS crash recovery, then stop and reopen Rakshak to start a supervised session. In **Settings → Clipboard**, you can keep the latest relay text copied while offline. After reconnecting, choose **Send saved text** or **Copy saved text here**. [Setup and limits](docs/rakshak/RELEASE.md#background-controls)

## Features by device

| Feature | Two Rakshak Macs | Rakshak with stock KDE Connect on Android |
| --- | --- | --- |
| Pairing and file transfer | Same Wi-Fi or built-in Tailscale | Same Wi-Fi or the Android Tailscale app on the same tailnet |
| Clipboard | Automatic bidirectional plain-text sync with per-device controls | Android may restrict background clipboard reads. Use **Send Clipboard** for phone-to-Mac when required |
| Remote input | Receiving Mac can grant keyboard and mouse independently. macOS Accessibility approval is required | Stock remote-input actions where supported |
| Screen sharing | The Mac sharing its screen approves each request and grants macOS Screen Recording permission. Viewing starts in view-only mode | Rakshak screen sharing requires Rakshak on both Macs |

For Android over mobile data, join the same tailnet in the phone’s Tailscale app. Add the Rakshak Mac’s private IPv4 in KDE Connect if your Android build offers a manual IP field, then complete device pairing. The embedded Tailscale node on the Mac carries Rakshak traffic only. [Network and permissions guide](docs/rakshak/RELEASE.md)

## Release verification

The release checklist covers window-close, Quit Window and Stop Rakshak behavior, clipboard in both directions, Android interoperability, permissions and two-Mac tests across separate Wi-Fi networks. The checklist records those runs when they are completed. [Build report](docs/rakshak/BUILD-REPORT.md) · [Manual testing](docs/rakshak/MANUAL-QA.md)

## Source and credits

Rakshak is an independent fork of KDE Connect based on `v26.08.3`. The macOS network helper uses the official Tailscale Go SDK. The orange Rakshak icon derives from the Newton School of Technology mark. [Architecture](docs/rakshak/ARCHITECTURE.md) · [REA baseline](docs/rakshak/BASELINE.md) · [Upstream KDE source](https://github.com/KDE/kdeconnect-kde/tree/v26.08.3) · [Tailscale SDK](https://pkg.go.dev/tailscale.com/tsnet) · [Branding and attribution](docs/rakshak/branding.md) · [Licenses](LICENSES) · [Helper third-party notices](tailnet/THIRD-PARTY-LICENSES.txt)
