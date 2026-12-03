# Rakshak 0.1.5v with built-in Tailscale · Manual testing

**Manual runs pending hain.** Har run ke liye Mac ya phone model, OS, Rakshak ya KDE Connect version, network mode, expected result, actual result aur Pass/Fail record karo. Dummy text aur test windows use karo. [Verified build checks](BUILD-REPORT.md)

## Install and identify the updated build

1. Dono Apple Silicon Macs par menu bar se purana Rakshak **Quit** karo. DMG kholo, **Rakshak.app** ko **Applications** mein drag karo aur existing app ke liye **Replace** chuno. Local copy `REA 1.2/rakshak-release` mein milegi. [Rakshak 0.1.5 DMG](https://github.com/kvianAR/Rakshak-0.1.1v-NST/releases/download/v0.1.5/Rakshak-0.1.5.dmg)
2. Applications se app launch karo. Menu bar se **Open Rakshak** chuno aur main title mein **Rakshak 0.1.5v** verify karo.
3. Welcome screen par orange Rakshak logo verify karo. Store cards aur unke arrows absent hone chahiye. **Settings** mein dono About options absent hone chahiye.
4. Settings ke end mein **Version 0.1.5v** aur **Updates and downloads coming soon** dekho. Text par click karne se download ya browser nahi khulna chahiye.
5. Agar existing paired install replace ki thi, **Devices** mein purani pairing check karo. Private sign-in aur saved manual peers ko verify karo jahan pehle se configured hon.

## Setup

1. **Mac A** aur **Mac B** par original KDE Connect quit karo, phir dono par same Rakshak build open karo. Phone par official KDE Connect use karo. App icon Finder, Dock aur menu bar mein verify karo. Light aur Dark Mode dono check karo.
2. Pehle same Wi-Fi par pair karo. Dono devices par displayed pairing verification match honi chahiye. Reject, accept, unpair aur pair again bhi verify karo.
3. **Mac A** par **Settings → Private network inside Rakshak → Connect private network** dabao. **Sign in to Tailscale** se browser approval complete karo. Rakshak mein wapas aakar **Connected** aur Mac A ka private IP dekho.
4. **Mac B** par wahi steps karo aur browser mein **same tailnet** join karo. Organization approval lage toh dono nodes approve hone ke baad aage badho.
5. Alag Wi-Fi wale run mein dono Macs par **Settings → Connection → Network mode → Private network** select karo. **Mac A** par **Private network device** se Mac B chuno aur **Discover selected device** dabao. Phir **Devices** mein Mac B kholo. Agar pair pending hai, verification code match karke accept karo. Fresh pairing test ke liye pehle existing pairing remove karo. **Connected via Private Network** dikhna chahiye.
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

- In **Settings → Connection → Manual peers**, enter a peer's Tailnet IPv4 and click **Save and discover**. Confirm **Saved. Looking for devices…** appears. Close and reopen Settings to confirm the address persists. Repeat with Return instead of clicking.
- Enter an invalid address and confirm the app reports the invalid input without overwriting the last saved list. Clear the field and save to remove all manual peers.
- Compare **Tailnet** in Rakshak with the network selected in Tailscale on the phone. If a saved peer is absent from Rakshak's tailnet device list, confirm both devices are approved in the same tailnet and check access policy.

- Run with the standalone Tailscale Mac app quit or absent on both Macs. Verify that Connect, browser approval, node status, and peer selection work from Rakshak.
- Approve one node and leave the other in sign-in or administrator approval. Expect no private pairing until both are connected and tailnet policy permits access.
- Mac B par **Disconnect private network** ya **Quit** use karo jab transfer chal raha ho. Verify karo ki private link aur transfer end ho jaate hain. **Connect private network** se dobara connect karke saved sign-in check karo.
- **Sign out of Tailscale** dabao aur verify karo ki next connect par browser sign-in phir maanga jaata hai. Invalid ya expired browser approval par Rakshak connected nahi dikhna chahiye.
- Transfer ordinary files and text both ways over the embedded path, then try clipboard, remote input and screen sharing. Disconnect and repeat on LAN to check the original path.

## Background clipboard and Quit

1. Dono Macs paired, awake aur connected rakho. **Clipboard synchronization** on rakho. Per-device clipboard settings mein incoming aur automatic outgoing sync allow karo.
2. Dono Macs par Rakshak ki main window red **×** se close karo. Menu bar icon dono par visible rehna chahiye.
3. Mac A ke TextEdit mein `A to B window closed` copy karo. Mac B ke TextEdit mein **⌘V** se wahi line paste honi chahiye. `B to A window closed` se reverse direction check karo. Rakshak ke andar **Send Clipboard** dabane ki zarurat nahi honi chahiye.
4. Mac B par menu bar se **Open Rakshak** chuno aur window dobara khulna verify karo. Phir Mac B ke Rakshak menu se **Quit** chuno. Mac A par naya text copy karo aur check karo ki Mac B ka clipboard usse update nahi hota. Naya text use karo taaki purani clipboard entry ko sync na samjho.
5. Mac B par Rakshak phir launch karo. Peer connect hone ke baad ek aur fresh line copy karke sync resume hona verify karo. Same Wi-Fi aur alag Wi-Fi runs ke results alag record karo.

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
