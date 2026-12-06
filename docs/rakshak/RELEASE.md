# Rakshak 0.1.6v

Rakshak is a macOS fork of KDE Connect 26.08.3 at commit `69ecd8e5cb07b37d49d696419049f3962d918057`. It uses the upstream C++/Qt/QML app, notification and tray UI, plugins, daemon, and KDE Connect protocol. Rakshak extensions use capability negotiation over the paired KDE Connect connection. Official phone apps can continue using the KDE features they advertise.

## Install and open

Quit KDE Connect before opening Rakshak. Copy Rakshak.app into Applications on each Mac. Open Rakshak, then choose **Open Rakshak** from its menu bar icon. Use **Quit** there to end the background service. The app reuses KDE Connect's macOS bundle identifier, device profile, and pairing files. Keep backups of your existing KDE Connect configuration. The developer build is ad-hoc signed. On another Mac, macOS may ask for explicit approval in Privacy & Security.

A new device identity requires an accessible login Keychain. Existing device keys can be migrated to Keychain from the original profile. The old private key file is retained for recovery. The app stops at startup if an identity recorded as stored in Keychain cannot be loaded. Review any login Keychain prompt for Rakshak or its daemon, especially after installing a new developer build.

## Connect two Macs from Rakshak

1. On both Macs, open **Settings → Private network inside Rakshak** and click **Connect private network**. A bundled Tailscale SDK helper starts with Rakshak after enabling this setting.
2. Click **Sign in to Tailscale** and approve the node in your browser. Use the same tailnet on both Macs. Your organization may require approval for the new nodes. Rakshak displays its own private IP when connected.
3. On either Mac, select the other Mac under **Private network device** and click **Discover selected device**. Go back to **Devices**, choose the discovered peer, and complete KDE Connect pairing. Repeat discovery from the other Mac if your network policy allows only one direction.
4. For an intentional different-Wi-Fi check, choose **Private network** under **Settings → Connection → Network mode** on both Macs. In **Auto**, a healthy same-Wi-Fi link can take priority.
5. **Disconnect private network** ends Rakshak's private sessions and keeps sign-in for next time. **Sign out of Tailscale** releases the current login. **Quit** ends the embedded process.

Both Macs use just Rakshak for day-to-day private connections. Each installation joins Tailscale as its own node with its own address. Browser-based Tailscale sign-in is required initially. Rakshak uses only TCP and UDP traffic needed by its KDE Connect features; the embedded node does not configure a system VPN, advertise an exit node, or route traffic for other apps.

## LAN, private networks and phones

- **LAN** discovers compatible devices on directly connected local subnets.
- **Private network** exchanges discovery with Tailscale peer addresses using the existing KDE Connect encrypted transport.
- **Auto** enables both routes and prefers an established LAN link over a private link for the same device.
- On each Mac, add peer Tailnet IPs or full `*.ts.net` MagicDNS names in **Settings → Connection → Manual peers**. Separate multiple entries with commas. Click **Save and discover** or press Return. Rakshak confirms when the addresses have been saved. Both peers must be reachable through the authorized private network. Avoid configuring router port forwarding.
- For the stock phone app over mobile data, connect that phone with the official Tailscale client on the same tailnet. The stock KDE Connect phone app needs its own OS network route because Rakshak runs only on the Macs. Add the reachable Rakshak node's Tailnet IPv4 address manually if the phone app offers that control. Approve pairing and compare the verification on both endpoints. The embedded Mac transport uses IPv4. External Tailnet addresses remain supported in the existing Manual peers workflow.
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

Use a native ARM64 KDE Craft prefix with the KDE Connect blueprint, macOS SDK and Go 1.27.4 or newer (or Go toolchain download enabled). The bundled helper uses the official Tailscale SDK pinned in `tailnet/go.mod`. See the KDE Craft instructions for installation and compiler prerequisites. Run these commands in a Bash shell from the checkout.

```bash
export RAKSHAK_SOURCE="$PWD"
export RAKSHAK_RELEASE_DIR="$RAKSHAK_SOURCE/../rakshak-release"
export RAKSHAK_CRAFT_ROOT="$HOME/.local/share/rakshak-craft"
source "$RAKSHAK_CRAFT_ROOT/craft/craftenv.sh"
craft --install-deps kde/applications/kdeconnect-kde
craft --no-cache --options "kde/applications/kdeconnect-kde.srcDir=$RAKSHAK_SOURCE" kde/applications/kdeconnect-kde
```

With an existing Craft build, rebuild and reinstall the updated source explicitly. Run the package command after a fresh build or a rebuild.

```bash
# Existing build only
craft --options "kde/applications/kdeconnect-kde.srcDir=$RAKSHAK_SOURCE" --make --install --qmerge kde/applications/kdeconnect-kde
craft --options "kde/applications/kdeconnect-kde.srcDir=$RAKSHAK_SOURCE" --package kde/applications/kdeconnect-kde
```

Craft stages the app with the upstream packaging name. Use the exporter with that staged app and the shared installer folder.

```bash
"$RAKSHAK_SOURCE/scripts/export-macos-release.sh" \
  "$RAKSHAK_CRAFT_ROOT/build/kde/applications/kdeconnect-kde/archive/Applications/KDE/KDE Connect.app" \
  "$RAKSHAK_RELEASE_DIR"
```

The exporter ad-hoc signs the app in local staging and writes one versioned `Rakshak-<version>.dmg` to the installer folder. For updates, get the latest DMG from that folder or from the private GitHub release with an account that has access. Quit Rakshak, mount the DMG, drag Rakshak.app into Applications, and select **Replace** when Finder prompts. Settings shows the installed version and marks in-app updates and downloads as coming soon.

The exporter stops if known workspace files, compiled debug bundles or local credential and state files are present in the staged app. Release builds omit the Go helper's debugging symbols and keep its runtime code. Keep local device profiles and credentials out of the build input. Anyone receiving the binary can inspect it. Provide corresponding source to recipients under the applicable GPL terms. For GitHub releases, the matching tag identifies the source. [Project licenses](../../LICENSES)

- [KDE Craft](https://develop.kde.org/docs/getting-started/building/craft/)
- [Official KDE Connect protocol and desktop source](https://github.com/KDE/kdeconnect-kde/tree/v26.08.3)
- [Official phone application](https://github.com/KDE/kdeconnect-android)
- [Tailscale installation](https://tailscale.com/docs/install)

## Version the next app release

1. Increment [RAKSHAK_VERSION.txt](../../RAKSHAK_VERSION.txt) before building a new app release. The next patch after `0.1.6` is `0.1.7`. For a minor or major release, follow SemVer.
2. Rebuild and export the app. The bundle and build fields use the numeric version. The visible product version appends `v`. The running version is shown in the main window title and at the bottom of Settings. The exporter checks the built version and names the DMG from it.
3. Verify the bundle signature, image, and SHA-256 checksums. Update the build report and QA results for that release.
4. Publish a new GitHub release under its matching tag, such as `v0.1.7`, with a versioned DMG and its checksum in the release notes. Keep the prior release available.

Documentation-only changes can go to `main` between app releases.

## Uninstall

Turn off Launch at Login in the Rakshak menu if enabled. Quit Rakshak and move its application bundle to the Trash. Keep the shared KDE Connect profile and Keychain item if you want to retain pairing. To reset a single peer, unpair it in the app. Use Privacy & Security and Login Items in System Settings to review any permissions previously granted.
