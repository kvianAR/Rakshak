# Rakshak 0.1.1v manual testing

**Sab rows pending hain.** Build compilation aur package signature checks alag hain. Is sheet mein device, OS version, KDE Connect version, network mode, expected result, actual result aur Pass/Fail record karo. Clipboard, keystrokes, private keys ya screen contents logs mein paste mat karo. Dummy text aur non-sensitive test windows use karo.

## Setup

1. **Mac A** aur **Mac B** par original KDE Connect quit karo, phir dono par same Rakshak build open karo. Phone par official KDE Connect use karo. App icon Finder, Dock aur menu bar mein verify karo. Light/Dark Mode aur app version bhi check karo.
2. Pehle same Wi-Fi par pair karo. Dono devices par displayed pairing verification match honi chahiye. Reject, accept, unpair aur pair again bhi verify karo.
3. Mac A aur B dono par **Settings → Private network inside Rakshak → Connect private network** dabao. **Sign in to Tailscale** se browser approval complete karo aur dono Macs ko same tailnet mein approve karo. Dono par **Connected** aur apna alag private IP dikhega. Doosra Mac select karke **Discover selected device** dabao aur **Devices** mein KDE pairing complete karo. Phone wale run ke liye phone par official Tailscale se same tailnet join karo aur stock KDE Connect mein Mac ka Rakshak private IP add karo.
4. **Permission test** ke liye Mac receiving side par Accessibility aur Screen Recording alag grant/revoke karo. System Settings prompt se daemon identify karo. Testing ke baad grants aur sessions apni preference par restore karo.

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

- Run with the standalone Tailscale Mac app quit or absent on both Macs. Verify that Connect, browser approval, node status, and peer selection work from Rakshak.
- Approve one node and leave the other in sign-in or administrator approval. Expect no private pairing until both are connected and tailnet policy permits access.
- Quit or click Disconnect on Mac B during a transfer. B should go offline, and reconnect should reuse the sign-in. Sign out, then confirm a new browser sign-in is needed.
- Transfer ordinary files and text both ways over the embedded path, then try clipboard, remote input and screen sharing. Disconnect and repeat on LAN to check the original path.

## Clipboard

- Run text in both directions between the Macs, then each Mac to and from the official phone. Paste in TextEdit using **Cmd+V** with Rakshak's main window closed. On Android try both normal copy and **Send Clipboard**. Record which method the particular phone supported.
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

- Verify name and pairing migration, notifications, battery status, connection status, file/text share, supported plugin actions, background operation when the window closes, visible menu controls, Launch at Login, and complete communication shutdown on Quit.
- Check that failed/malformed packets in the existing upstream tests are rejected. Verify stale or revoked devices cannot perform sensitive actions. Use dummy text and inspect logs for clipboard content, key content, or screen data.
- Optional CLI suite you can run after the Craft build. From the build directory shown by Craft, run `ctest --output-on-failure` and record the results. Some upstream cases expect a usable Qt and D-Bus environment.
- Measure app launch time, idle CPU, and memory in Activity Monitor or with `ps -o pid,%cpu,rss,etime -p PID`. Capture a one-minute idle sample for both Rakshak processes.
- Record 10 clipboard transfers on LAN and 10 on Private using synchronized capture or two screens in one recording. Note median, slowest sample, any failed transfers, and whether the phone needed Send Clipboard.
- Record LAN/Private reconnection time and, while sharing a nonsensitive animated window, note selected vs observed FPS, visual delay, dropped/stalled frames, and host/viewer CPU and memory. Leave every unmeasured result blank.
