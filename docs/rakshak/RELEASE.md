# Rakshak 0.1.1v

Rakshak is a macOS fork of KDE Connect 26.08.3 at commit `69ecd8e5cb07b37d49d696419049f3962d918057`. It uses the upstream C++/Qt/QML app, notification and tray UI, plugins, daemon, and KDE Connect protocol. Rakshak extensions use capability negotiation over the paired KDE Connect connection. Official phone apps can continue using the KDE features they advertise.

## Install and open

Quit KDE Connect before opening Rakshak. Copy Rakshak.app into Applications on each Mac. Open Rakshak, then choose **Open Rakshak** from its menu bar icon. Use **Quit** there to end the background service. The app reuses KDE Connect's macOS bundle identifier, device profile, and pairing files. Keep backups of your existing KDE Connect configuration. The developer build is ad-hoc signed. On another Mac, macOS may ask for explicit approval in Privacy & Security.

A new device identity requires an accessible login Keychain. Existing device keys can be migrated to Keychain from the original profile. The old private key file is retained for recovery. The app stops at startup if an identity recorded as stored in Keychain cannot be loaded. Review any login Keychain prompt for Rakshak or its daemon, especially after installing a new developer build.

## LAN, private networks and phones

- **LAN** discovers compatible devices on directly connected local subnets.
- **Private network** exchanges discovery with Tailscale peer addresses using the existing KDE Connect encrypted transport.
- **Auto** enables both routes and prefers an established LAN link over a private link for the same device.
- On each Mac, add peer Tailnet IPs or full `*.ts.net` MagicDNS names in **Settings → Connection → Manual peers**. Separate multiple entries with commas. Press Return and refresh devices. Both peers must be reachable through the authorized private network. Avoid configuring router port forwarding.
- Install the official Tailscale app separately on each Mac and the phone, join the same permitted tailnet, and confirm its policy permits peer communication. In the official phone KDE Connect app, add the Mac's Tailnet IPv4 address manually if the app offers that control. Approve pairing and compare the verification displayed on both endpoints.
- Original phone clipboard behaviour depends on Android or iOS and on the installed KDE Connect version. Use **Send Clipboard** on Android when its OS restricts background clipboard reads. The phone has no Rakshak screen sharing action.
- The periodic offline retry uses configured peer destinations. **Retry when offline** excludes that device from triggering the periodic retry. Discovery initiated by another device, a network change, or Refresh is still possible. **Disconnect network** pauses the peer in this run until you choose **Reconnect**, restart Rakshak, or remove the pairing.
- MagicDNS resolution accepts only Tailscale IPv4 and IPv6 result ranges. The Private profile is intended for Tailscale and compatible tailnets. It does not recognize arbitrary routed subnets as private networks.

## Clipboard, input and screen permissions

- Use **Settings → Connection → Clipboard synchronization** for the global switch. Use a device's plugin settings → **Clipboard sync** to configure incoming, outgoing, and automatic outgoing copies. Copy regular plain text in either direction, then paste directly in a normal app. The plain-text wire limit is 1 MiB of UTF-8. Clipboard protection depends on macOS pasteboard markers and KDE password-manager hints.
- Set **Receive remote input** plugin permissions separately for keyboard and mouse on the receiving Mac. Both default off. Approve the Accessibility request for the daemon through macOS System Settings. For a paired Mac, open **Remote Control** on the sending Mac. A compatible original phone can use its stock remote-input control.
- The receiving Mac shows an active session and a stop action in the device menu. **Stop remote input** turns both permissions off for that peer. An idle session releases held mouse buttons. System keyboard layouts and supported shortcuts should be checked on the actual devices.
- On the receiving Mac's **Screen Sharing** page, enable requests for the specific paired Mac. On the viewing Mac, choose **Request screen access**. On the sharing Mac, pick the display, 480p/720p/1080p, and 15 or 30 FPS, then **Accept**. macOS must grant Screen Recording to the Rakshak daemon. Use **Stop** on the sharing page or in the menu bar to revoke the active stream.
- Screen Sharing uses ScreenCaptureKit and JPEG frames over the authenticated KDE connection. The viewer opens in view-only mode. **Show remote controls** adds the existing trackpad and keyboard panel while viewing, subject to the receiving Mac’s separate grants. Screen sharing has session expiry and a viewer heartbeat. Slow connections drop frames when the outgoing queue is full. Native resolution, 60 FPS, hardware H.264 encoding, and adaptive resolution are outside this release's implementation.

## Build from this source

Use a native ARM64 KDE Craft prefix with the KDE Connect blueprint and macOS SDK. See the KDE Craft instructions for installation and compiler prerequisites. Run these commands in a Bash shell from the checkout.

```bash
export RAKSHAK_SOURCE="$PWD"
export RAKSHAK_CRAFT_ROOT="$HOME/.local/share/rakshak-craft"
source "$RAKSHAK_CRAFT_ROOT/craft/craftenv.sh"
craft --install-deps kde/applications/kdeconnect-kde
craft --no-cache --options "kde/applications/kdeconnect-kde.srcDir=$RAKSHAK_SOURCE" kde/applications/kdeconnect-kde
craft --options "kde/applications/kdeconnect-kde.srcDir=$RAKSHAK_SOURCE" --package kde/applications/kdeconnect-kde
```

Craft stages the app with the upstream packaging name. Use the exporter with that staged app and a new output directory.

```bash
"$RAKSHAK_SOURCE/scripts/export-macos-release.sh" \
  "$RAKSHAK_CRAFT_ROOT/build/kde/applications/kdeconnect-kde/archive/Applications/KDE/KDE Connect.app" \
  "$HOME/.local/share/rakshak-release/0.1.1"
```

Use a local destination for the unpacked app because a File Provider folder can add Finder metadata rejected by strict signature verification. The installer image carries its own signed app bundle. The exporter copies the completed bundle to `Rakshak.app`, ad-hoc signs it, and generates `Rakshak-0.1.1.dmg`. The release uses an ARM64 Craft dependency set with a macOS 14.4 minimum.

- [KDE Craft](https://develop.kde.org/docs/getting-started/building/craft/)
- [Official KDE Connect protocol and desktop source](https://github.com/KDE/kdeconnect-kde/tree/v26.08.3)
- [Official phone application](https://github.com/KDE/kdeconnect-android)
- [Tailscale installation](https://tailscale.com/docs/install)

## Uninstall

Turn off Launch at Login in the Rakshak menu if enabled. Quit Rakshak and move its application bundle to the Trash. Keep the shared KDE Connect profile and Keychain item if you want to retain pairing. To reset a single peer, unpair it in the app. Use Privacy & Security and Login Items in System Settings to review any permissions previously granted.
