# Rakshak macOS architecture

```mermaid
flowchart LR
    UI[Qt and Kirigami device windows]
    Menu[macOS menu bar]
    Daemon[KDE Connect daemon]
    Pairing[Device identity and pairing]
    LAN[Local discovery]
    VPN[Tailnet peer discovery]
    LinuxKDE[Official KDE Connect peers]
    Mac[Rakshak peers]
    Clipboard[macOS pasteboard]
    Input[Accessibility and CoreGraphics]
    Capture[ScreenCaptureKit]
    UI --> Daemon
    Menu --> Daemon
    Daemon --> Pairing
    Pairing --> LAN
    Pairing --> VPN
    LAN --> LinuxKDE
    VPN --> LinuxKDE
    LAN --> Mac
    VPN --> Mac
    Daemon --> Clipboard
    Daemon --> Input
    Daemon --> Capture
```

The launcher owns the private D-Bus session and starts the communication daemon. The existing UI and CLI communicate with the daemon through KDE Connect's scriptable interfaces. Configuration continues to use the upstream KDE Connect directory. New macOS device private keys use the login Keychain.

Network settings control the allowed route and discovery behaviour. LAN accepts peers on local interfaces. Private mode limits discovery and connection establishment to Tailscale address ranges. Auto can use either and prefers a live LAN route. The VPN path still goes through KDE Connect device pairing and certificate checks. One LAN device link is retained per device identity. A device can be paused until the user reconnects.

Clipboard and remote input reuse KDE Connect packets. Each receiving plugin applies its own permissions. Remote input requires an authorized device and macOS Accessibility permission, with a per-device backend gate for keyboard and mouse. The receiving daemon makes no browser or native input calls until the relevant local grant is present.

Screen sharing adds one mutually advertised Rakshak packet type. The receive handler checks the paired link, negotiated capability, request state and session identifier. The host stores permission separately from remote input, then asks for approval for each screen request. ScreenCaptureKit captures the approved display and the sender bounds the frames. The viewer decodes JPEG in memory. Stop, permission loss, heartbeat expiry, or disconnect ends capture and clears the viewer.
