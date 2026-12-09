# Rakshak 0.1.10v · Manual testing

**Manual runs pending hain.** Har run ke liye Mac ya phone model, OS, Rakshak ya KDE Connect version, network mode, expected result, actual result aur Pass/Fail record karo. Dummy text aur test windows use karo. [Verified build checks](BUILD-REPORT.md)

## Install and identify the updated build

1. Dono Apple Silicon Macs par purana Rakshak **Stop Rakshak** ya older build mein menu bar ke **Quit** se band karo. DMG kholo, **Rakshak.app** ko **Applications** mein drag karo aur existing app ke liye **Replace** chuno. Installer `Rakshak-0.1.10.dmg` local `REA 1.2/rakshak-release` folder aur private GitHub release mein milega. [Download DMG](https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/download/v0.1.10/Rakshak-0.1.10.dmg)
2. Applications se app launch karo. Menu bar se **Open Rakshak** chuno aur main title mein **Rakshak 0.1.10v** verify karo.
3. Welcome screen par orange Rakshak logo verify karo. Store cards aur unke arrows absent hone chahiye. **Settings** mein dono About options absent hone chahiye.
4. **Settings → General** mein **Version 0.1.10v** aur **Updates and downloads coming soon** dekho. Text par click karne se download ya browser nahi khulna chahiye.
5. Agar existing paired install replace ki thi, **Devices** mein purani pairing check karo. Private sign-in aur saved manual peers ko verify karo jahan pehle se configured hon.

## Internet Relay on separate networks

1. Mac A aur Mac B alag networks par rakho, jaise home Wi-Fi aur office Wi-Fi. Relay-only test ke liye built-in Tailscale disconnect karo. Dono par same HTTPS relay address enter karo. [Server setup](RELEASE.md#internet-relay)
2. Mac A se **Add Device** karo, code privately Mac B ko bhejo, aur B par **Join with code** chuno. Sirf A par approve karke clipboard copy karo. B ko content tabhi milna chahiye jab dono activate hon aur status **Connected via Internet Relay** dikhaye.
3. Dono codes compare karke B par bhi approve karo. Dono directions mein alag text copy karo. Receiving Mac ki **Notes** ya **TextEdit** app mein paste karo. Rakshak ki window close karke repeat karo.
4. Preview mein image selection copy karo aur receiving Mac par **Notes** mein paste karo. Actual image dikhni chahiye. Dono directions test karo. Phir **Control+Shift+Command+4** se region capture lo aur same test repeat karo.
5. **Auto-send screenshots** off rakhkar **Shift+Command+4** se file save karo. Peer ka clipboard update nahi hona chahiye. Toggle on karke ek naya screenshot save karo, phir peer par paste karke verify karo. Existing screenshot aur normal image file ko folder mein copy karke dekho ki unse auto-send trigger na ho.
6. Relay server ya Mac B ka network thodi der band karo. Wapas aane par reconnect aur fresh clipboard test karo. A ka saved Keychain pairing app restart ke baad use hona chahiye. Phir **Forget relay device** se pair remove karo aur confirm karo ki clipboard update ruk gaya.
7. Ek naya invite expire hone do aur expired code se join try karo. Pehle se used code bhi try karo. Kisi bhi case mein doosri pairing activate nahi honi chahiye.
8. Relay disconnect karke original Tailscale route par text, image clipboard aur normal file sharing phir verify karo. Phone par stock KDE Connect ki existing behavior alag run mein check karo.

### 0.1.10v audit regressions

- Start relay pairing on A and wait at least 40 seconds before joining from B. Repeat after cancelling and starting another invitation. For self-hosted relay checks, run the new executable on the server.
- On both LAN and built-in Tailscale, copy a small PNG or take a clipboard screenshot on A. Paste it into Notes on B and reverse the directions. Cancel or interrupt one transfer, then try again.
- With offline text enabled, copy a test line while Rakshak is stopped. Open Rakshak while its relay peer is offline. Confirm the saved item stays unchanged until a fresh copy is made.
- If recovery approval is pending, try **Cancel recovery setup**. Enable it again, approve in macOS Login Items, and verify **Stop Rakshak** leaves the current session stopped.

## Setup

1. **Mac A** aur **Mac B** par original KDE Connect quit karo, phir dono par same Rakshak build open karo. Phone par official KDE Connect use karo. App icon Finder, Dock aur menu bar mein verify karo. Light aur Dark Mode dono check karo.
2. Pehle same Wi-Fi par pair karo. Dono devices par displayed pairing verification match honi chahiye. Reject, accept, unpair aur pair again bhi verify karo.
3. **Mac A** par **Settings → Network → Private network inside Rakshak → Connect private network** dabao. **Sign in to Tailscale** se browser approval complete karo. Rakshak mein wapas aakar **Connected** aur Mac A ka private IP dekho.
4. **Mac B** par wahi steps karo aur browser mein **same tailnet** join karo. Organization approval lage toh dono nodes approve hone ke baad aage badho.
5. Alag Wi-Fi wale run mein dono Macs par **Settings → Network → Network mode → Private network** select karo. **Mac A** par **Private network device** se Mac B chuno aur **Discover selected device** dabao. Phir **Devices** mein Mac B kholo. Agar pair pending hai, verification code match karke accept karo. Fresh pairing test ke liye pehle existing pairing remove karo. **Connected via Private Network** dikhna chahiye.
6. Phone wale mobile-data run mein phone par official Tailscale se same tailnet join karo. Stock KDE Connect mein Mac ke Rakshak ka private IPv4 manually add karo, agar phone app woh option deta hai.
7. **Permission test** ke liye Mac receiving side par Accessibility aur Screen Recording alag grant/revoke karo. System Settings prompt se daemon identify karo. Testing ke baad grants aur sessions apni preference par restore karo.

## Network scenarios

| Run | Devices and path | Expected result |
|---|---|---|
| 1 | A ↔ B on same Wi-Fi, LAN | Discovery, matched pairing and LAN label |
| 2 | A ↔ B on different Wi-Fi networks, Private | Both use embedded sign-in, discover one another without typing the IP, then pair. Check Private Network label |
| 3 | A ↔ stock phone on same Wi-Fi | Discover, pair, exchange text/files, inspect only compatible device actions |
| 4 | A on Wi-Fi ↔ stock phone on LTE/5G, both on Tailscale | With Wi-Fi off on phone, try pairing by the Mac's Tailnet IPv4 and repeat phone clipboard/file tests |
| 5 | A → B plus phone, three different connections | B and phone can both be paired and receive fresh A clipboard in the same run |
| 6 | A ↔ B, Auto with both interfaces available | LAN preferred. Switch one Mac to another Wi-Fi and record path and reconnection time |
| 7 | A ↔ B, interrupt one device for 30 seconds | Device goes offline. Check auto retry, manual reconnect and fresh clipboard after recovery |
| 8 | A disconnects B from device page | Session closes and stays paused until Reconnect. Confirm the two devices reconnect on demand |
| 9 | Devices on network but unpaired or unpaired during session | File, input, screen, and clipboard access require pairing and end on unpair |

## Embedded private connection

- In **Settings → Network → Manual peers**, enter a peer's Tailnet IPv4 and click **Save and discover**. Confirm **Saved. Looking for devices…** appears. Close and reopen Settings to confirm the address persists. Repeat with Return instead of clicking.
- Enter an invalid address and confirm the app reports the invalid input without overwriting the last saved list. Clear the field and save to remove all manual peers.
- Compare **Tailnet** in Rakshak with the network selected in Tailscale on the phone. If a saved peer is absent from Rakshak's tailnet device list, confirm both devices are approved in the same tailnet and check access policy.

- Run with the standalone Tailscale Mac app quit or absent on both Macs. Verify that Connect, browser approval, node status, and peer selection work from Rakshak.
- Approve one node and leave the other in sign-in or administrator approval. Expect no private pairing until both are connected and tailnet policy permits access.
- Mac B par **Disconnect private network** ya **Stop Rakshak** use karo jab transfer chal raha ho. Verify karo ki private link aur transfer end ho jaate hain. **Connect private network** se dobara connect karke saved sign-in check karo.
- **Sign out of Tailscale** dabao aur verify karo ki next connect par browser sign-in phir maanga jaata hai. Invalid ya expired browser approval par Rakshak connected nahi dikhna chahiye.
- Transfer ordinary files and text both ways over the embedded path, then try clipboard, remote input and screen sharing. Disconnect and repeat on LAN to check the original path.

## Background, window quit and full stop

1. Dono Macs paired, awake aur connected rakho. Clipboard sync on rakho. Red **×** se Mac B ki window band karo. Mac A par fresh text copy karo aur Mac B par paste karo.
2. Mac B par window phir kholo. Ek run mein **⌘Q** aur doosre mein menu bar se **Quit Window** chuno. Dono runs mein window close honi chahiye, icon visible rehna chahiye aur fresh clipboard sync chalni chahiye.
3. **Settings → Background → Show menu bar icon** off karo aur window band karo. Icon gayab hona chahiye aur clipboard sync chalni chahiye. Finder mein **Applications → Rakshak** dobara kholo. Window reopen karke **Show menu bar icon** on karo aur icon wapas verify karo.
4. **Settings → Background → Stop Rakshak** dabao. Window aur icon band hone chahiye. Mac A se fresh text copy karke verify karo ki Mac B par purana clipboard hi hai. Phir Applications se Rakshak phir kholo aur sync resume check karo.
5. Optional recovery check. In Activity Monitor, stop the `kdeconnectd` child of Rakshak while keeping the menu bar app open. Verify a new communication process appears and fresh clipboard transfer resumes after the peer connects. Repeat with the active `rakshak-tailnet` or `rakshak-relay` client helper. Keep the HTTPS server running during the relay check.
6. If you use **Launch at Login**, enable it from the menu bar and check that Rakshak starts after your next macOS sign-in. Repeat the window-quit and explicit-stop checks on the chosen network route.

## Full-app recovery and offline text

1. **Settings → Background → Enable crash recovery** chuno. macOS approval aaye toh Login Items & Extensions mein approve karo. App se **Stop Rakshak** karke Applications se kholo. Background tab mein current session ka recovery status check karo.
2. Sirf test session mein crash simulate karke check karo ki naya Rakshak process launch hota hai aur peer reconnect hota hai. **Stop Rakshak** dabane ke baad current session ka restart nahi hona chahiye. System Settings mein recovery disable karke behavior repeat karo.
3. Dono Macs Internet Relay se pair karo. Sender par **Settings → Clipboard → Keep latest text while offline** on karo aur doosre Mac ka network disconnect karo. Rakshak ka reconnect status dikhne par do alag test strings copy karo.
4. Sender ko close karke reopen karo. **Copy saved text here** se latest string recover honi chahiye. Receiver ka network wapas on karo. Verify karo ki uska clipboard tab tak replace nahi hua. **Send saved text** chuno aur receiving Mac par latest string paste karo.
5. **Clear saved text** dabao. Queue off aur **Forget relay device** ke baad bhi purana item available nahi hona chahiye. Regular text, image aur screenshots ko online test karo. Tailscale aur LAN ke current copy-paste checks bhi repeat karo.
6. Managed Mac ke liye admin-approved Developer ID build par signing identity, notarization aur allowlist behavior verify karo, agar aisa setup available ho.

## Clipboard

- Run text in both directions between each Mac and the official phone app. On Android try both normal copy and **Send Clipboard**. Record which method the particular phone supported.
- Copy one string on A and paste on B and phone. Repeat on LAN and Private.
- Try Unicode, Hindi, emoji, multiline text, URL, code indentation, leading/trailing whitespace, repeated text, and a payload above the 1 MiB text limit. Copy different text simultaneously on A and B and watch for loops or repeated overwrites.
- Turn off global sync, then test the two directional toggles individually and automatic outgoing versus manual send. Repeat after unpair and interrupt/reconnect. With a test vault or dummy data, confirm concealed pasteboard content is not transmitted.
- Verify existing compatible image/file clipboard and ordinary KDE file transfers, including empty files and multi-file transfers, independently from plain text.

## Remote input

- On Mac A, try both permissions off, keyboard only, mouse only, and both on. Repeat with B as receiver, on LAN and Private. With both off, the receiving Mac must ignore all actions. Mouse-only must block typing. Keyboard-only must block pointer actions.
- Test normal input, modifiers, Cmd shortcuts, arrows, Enter, Escape and Unicode. Test movement, clicks, double-click, scroll, drag and multiple displays. Test the original phone's stock remote-input control where offered.
- Deny Accessibility and try input. Enable it, try again, then revoke it during a drag. Test the menu-bar stop action and disconnect mid-drag. Verify the button and modifiers are released and further input is blocked.
- Unpair and verify the former peer cannot send keyboard or mouse events. The visible session should end when the device disconnects or goes idle.

## Screen sharing

- Try A viewing B, then B viewing A. Repeat on LAN and Private. Confirm an initial request does not show frames until the sharing Mac accepts.
- Test default off, deny, approval and rejection after expiry. Test selecting displays and each offered quality and FPS setting. Toggle windowed and full-screen view.
- Turn remote keyboard and mouse permissions off during a screen session and confirm the screen stays viewable while input is blocked. Then select **Show remote controls** during the stream and verify each input direction with the intended receiving permissions.
- Stop from the sharing Mac's menu bar, remove Screen Recording permission mid-session, and disconnect one endpoint. The viewer must stop receiving frames and the host capture status must clear. Confirm the official phone UI is offered only the compatible features, with no Rakshak screen action.

## Regression, logs and performance

- Verify name and pairing migration, notifications, battery status, connection status, file/text share, supported plugin actions, visible menu controls and Launch at Login.
- Check that failed/malformed packets in the existing upstream tests are rejected. Verify stale or revoked devices cannot perform sensitive actions. Use dummy text and inspect logs for clipboard content, key content, or screen data.
- Optional CLI suite you can run after the Craft build. From the build directory shown by Craft, run `ctest --output-on-failure` and record the results. Some upstream cases expect a usable Qt and D-Bus environment.
- Measure app launch time, idle CPU, and memory in Activity Monitor or with `ps -o pid,%cpu,rss,etime -p PID`. Capture a one-minute idle sample with LAN only, then with the built-in private network active. Include the `rakshak-tailnet` helper in the private-network run.
- Record 10 clipboard transfers on LAN and 10 on Private using synchronized capture or two screens in one recording. Note median, slowest sample, any failed transfers, and whether the phone needed Send Clipboard.
- Record LAN/Private reconnection time and, while sharing a nonsensitive animated window, note selected vs observed FPS, visual delay, dropped/stalled frames, and host/viewer CPU and memory. Leave every unmeasured result blank.
