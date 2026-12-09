// SPDX-FileCopyrightText: 2022 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.kdeconnect
import org.kde.kdeconnect.app

Kirigami.ScrollablePage
{
    id: page
    title: i18nc("@title:window", "Settings")
    readonly property var tailnet: JSON.parse(tailnetProperty.value ?? "{}")
    property bool savingPeers: false

    function savePeers(): void {
        if (savingPeers) {
            return;
        }
        savingPeers = true;
        peerSaveResult.text = i18n("Saving peer addresses…");
        saveResponse.setPendingCall(DaemonDbusInterface.saveManualPeers(manualPeersField.text));
    }

    DBusProperty {
        id: tailnetProperty
        object: DaemonDbusInterface
        read: "tailnetStatus"
        defaultValue: "{}"
    }

    ColumnLayout {
        TabBar {
            id: settingsTabs
            visible: Qt.platform.os === "osx"
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing

            TabButton { text: i18n("General") }
            TabButton { text: i18n("Network") }
            TabButton { text: i18n("Clipboard") }
            TabButton { text: i18n("Background") }
        }

        FormCard.FormHeader {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 0
            title: i18n("This Mac")
        }

        FormCard.FormCard {
            visible: Qt.platform.os !== "osx" || settingsTabs.currentIndex === 0
            Layout.topMargin: Qt.platform.os === "osx" ? 0 : Kirigami.Units.gridUnit

            FormCard.FormTextFieldDelegate {
                id: deviceNameField
                text: announcedNameProperty.value
                onAccepted: DaemonDbusInterface.setAnnouncedName(text);
                label: i18n("Device name")

                DBusProperty {
                    id: announcedNameProperty
                    object: DaemonDbusInterface
                    read: "announcedName"
                    defaultValue: ""
                }
            }
        }

        FormCard.FormHeader {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 1
            title: i18nc("@title:group", "Connection")
        }

        FormCard.FormCard {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 1

            DBusProperty {
                id: networkModeProperty
                object: DaemonDbusInterface
                read: "networkMode"
                defaultValue: "auto"
            }

            FormCard.FormComboBoxDelegate {
                text: i18n("Network mode")
                model: [i18n("Auto"), i18n("LAN"), i18n("Private network")]
                readonly property var modes: ["auto", "lan", "private"]
                currentIndex: Math.max(0, modes.indexOf(networkModeProperty.value))
                onActivated: index => DaemonDbusInterface.setNetworkMode(modes[index])
            }

            FormCard.FormTextFieldDelegate {
                id: manualPeersField
                label: i18n("Manual peers")
                text: DaemonDbusInterface.customDevices.join(", ")
                placeholderText: i18n("Tailnet IP or full MagicDNS name")
                onAccepted: page.savePeers()
            }

            FormCard.FormButtonDelegate {
                text: i18n("Save and discover")
                enabled: !page.savingPeers
                onClicked: page.savePeers()
            }

            FormCard.FormTextDelegate {
                id: peerSaveResult
                visible: text.length > 0
            }

            DBusAsyncResponse {
                id: saveResponse
                autoDelete: false
                onSuccess: saved => {
                    page.savingPeers = false;
                    if (saved) {
                        manualPeersField.text = Qt.binding(() => DaemonDbusInterface.customDevices.join(", "));
                        peerSaveResult.text = i18n("Saved. Looking for devices…");
                    } else {
                        peerSaveResult.text = i18n("Enter IP addresses or full MagicDNS names, separated by commas.");
                    }
                }
                onError: () => {
                    page.savingPeers = false;
                    peerSaveResult.text = i18n("Could not save peer addresses. Reopen Rakshak and try again.");
                }
            }
        }

        FormCard.FormHeader {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 1
            title: i18nc("@title:group", "Private network inside Rakshak")
        }

        FormCard.FormCard {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 1

            FormCard.FormTextDelegate {
                text: {
                    switch (page.tailnet.state) {
                    case "Running": return i18n("Connected • %1", page.tailnet.ip ?? "");
                    case "Starting": return i18n("Starting the private network…");
                    case "NeedsLogin": return i18n("Sign in to connect this Mac");
                    case "NeedsMachineAuth": return i18n("Waiting for the tailnet administrator to approve this device");
                    case "Error": return i18n("Private network failed to start. Try connecting again.");
                    default: return i18n("Private network is off");
                    }
                }
            }

            FormCard.FormTextDelegate {
                visible: page.tailnet.state === "Running" && !!page.tailnet.network
                text: i18n("Tailnet: %1", page.tailnet.network ?? "")
            }

            FormCard.FormTextDelegate {
                visible: page.tailnet.state === "Running" && text.length > 0
                text: {
                    const saved = DaemonDbusInterface.customDevices;
                    const peers = page.tailnet.peers ?? [];
                    const missing = saved.filter(host => /^100[.]/.test(host) && !peers.some(peer => peer.ip === host));
                    if (missing.length > 0) {
                        return i18n("Saved peer not visible in this tailnet: %1. Check the other device’s Tailscale connection and tailnet access.", missing.join(", "));
                    }
                    if (peers.length === 0) {
                        return i18n("No peers visible. Connect the other device to this tailnet and check its access.");
                    }
                    return "";
                }
            }

            FormCard.FormButtonDelegate {
                text: page.tailnet.state === "Error" ? i18n("Retry private network") : i18n("Connect private network")
                visible: !["Running", "Starting", "NeedsLogin", "NeedsMachineAuth"].includes(page.tailnet.state)
                onClicked: {
                    if (networkModeProperty.value === "lan") {
                        DaemonDbusInterface.setNetworkMode("auto");
                    }
                    DaemonDbusInterface.tailnetAction("connect");
                }
            }

            FormCard.FormButtonDelegate {
                text: i18n("Sign in to Tailscale")
                visible: !!page.tailnet.url || page.tailnet.state === "NeedsLogin"
                onClicked: {
                    if (page.tailnet.url) {
                        Qt.openUrlExternally(page.tailnet.url);
                    } else {
                        DaemonDbusInterface.tailnetAction("login");
                    }
                }
            }

            FormCard.FormComboBoxDelegate {
                id: privatePeer
                text: i18n("Private network device")
                visible: page.tailnet.state === "Running" && count > 0
                model: (page.tailnet.peers ?? []).map(peer => peer.name + (peer.online ? "" : " • " + i18n("Offline")))
                currentIndex: 0
            }

            FormCard.FormButtonDelegate {
                text: i18n("Discover selected device")
                visible: page.tailnet.state === "Running" && privatePeer.count > 0
                onClicked: {
                    const peer = page.tailnet.peers[privatePeer.currentIndex];
                    if (peer) {
                        DaemonDbusInterface.addTailnetPeer(peer.ip);
                    }
                }
            }

            FormCard.FormButtonDelegate {
                text: i18n("Disconnect private network")
                visible: ["Running", "Starting", "NeedsLogin", "NeedsMachineAuth"].includes(page.tailnet.state)
                onClicked: DaemonDbusInterface.tailnetAction("disconnect")
            }

            FormCard.FormButtonDelegate {
                text: i18n("Sign out of Tailscale")
                visible: page.tailnet.state === "Running"
                onClicked: DaemonDbusInterface.tailnetAction("logout")
            }
        }

        FormCard.FormHeader {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 3
            title: i18nc("@title:group", "Background")
        }

        FormCard.FormCard {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 3

            FormCard.FormCheckDelegate {
                text: i18n("Show menu bar icon")
                description: i18n("Sync continues with the icon hidden. Open Rakshak from Applications to return.")
                checked: Qt.platform.os === "osx" && DaemonDbusInterface.rakshakMenuBarIconVisible()
                onToggled: DaemonDbusInterface.setRakshakMenuBarIconVisible(checked)
            }

            FormCard.FormButtonDelegate {
                id: recoveryButton
                property string status: ""
                property bool changing: false

                function refresh(): void {
                    status = DaemonDbusInterface.rakshakRecoveryStatus()
                }

                Component.onCompleted: {
                    if (Qt.platform.os === "osx")
                        refresh()
                }
                text: ["enabled", "active"].includes(status) ? i18n("Disable crash recovery") : i18n("Enable crash recovery")
                description: {
                    switch (status) {
                    case "active": return i18n("macOS can reopen Rakshak after a crash.")
                    case "enabled": return i18n("Enabled. Stop Rakshak and open it again to start a supervised session.")
                    case "approval": return i18n("Approve Rakshak in macOS Login Items, then reopen Settings.")
                    case "unavailable": return i18n("Install Rakshak in Applications to enable recovery.")
                    case "error": return i18n("Could not change recovery. Check macOS Login Items.")
                    default: return i18n("Let macOS restart Rakshak after a crash.")
                    }
                }
                enabled: !changing
                onClicked: {
                    changing = true
                    const currentStatus = DaemonDbusInterface.rakshakRecoveryStatus()
                    recoveryResponse.setPendingCall(DaemonDbusInterface.setRakshakRecoveryEnabled(!["enabled", "active"].includes(currentStatus)))
                }
            }

            FormCard.FormButtonDelegate {
                text: i18n("Cancel recovery setup")
                visible: recoveryButton.status === "approval"
                enabled: !recoveryButton.changing
                onClicked: {
                    recoveryButton.changing = true
                    recoveryResponse.setPendingCall(DaemonDbusInterface.setRakshakRecoveryEnabled(false))
                }
            }

            DBusAsyncResponse {
                id: recoveryResponse
                autoDelete: false
                onSuccess: status => {
                    recoveryButton.status = status
                    recoveryButton.changing = false
                }
                onError: () => {
                    recoveryButton.status = "error"
                    recoveryButton.changing = false
                }
            }

            FormCard.FormButtonDelegate {
                text: i18n("Stop Rakshak")
                description: i18n("Stop background sync and connections until Rakshak opens again.")
                onClicked: DaemonDbusInterface.stopRakshak()
            }
        }

        FormCard.FormHeader {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 1
            title: i18nc("@title:group", "Internet Relay")
        }

        FormCard.FormCard {
            id: relayCard
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 1

            readonly property var relay: JSON.parse(relayProperty.value || "{}")
            readonly property bool busy: ["connecting", "offline", "connected", "verify"].includes(relay.state)

            DBusProperty {
                id: relayProperty
                object: DaemonDbusInterface
                read: "relayStatus"
                defaultValue: "{}"
            }

            FormCard.FormTextDelegate {
                text: i18n("Sync text and images with a paired Rakshak Mac over the internet.")
            }

            FormCard.FormTextFieldDelegate {
                id: relayServer
                label: i18n("Relay server")
                placeholderText: "https://relay.example.com"
                text: relayCard.relay.server ?? ""
                enabled: !relayCard.busy && !relayCard.relay.hasPair
            }

            FormCard.FormTextDelegate {
                text: {
                    switch (relayCard.relay.state) {
                    case "connected": return i18n("Connected via Internet Relay")
                    case "connecting": return i18n("Connecting to the relay or waiting for the other Mac…")
                    case "offline": return i18n("Connection interrupted. Retrying…")
                    case "verify": return relayCard.relay.approved
                        ? i18n("Approved. Waiting for the other Mac…")
                        : i18n("Compare the verification code on both Macs before approving.")
                    case "expired": return i18n("Pairing code expired. Add the device again.")
                    case "invalidCode": return i18n("Enter the complete pairing code from the other Mac.")
                    case "invalidServer": return i18n("Enter a valid HTTPS relay address.")
                    case "keychainError": return i18n("Rakshak could not access this pairing in Keychain.")
                    case "error": return i18n("The relay helper stopped. Try connecting again.")
                    default: return i18n("Internet Relay is off.")
                    }
                }
            }

            FormCard.FormButtonDelegate {
                text: i18n("Add Device")
                enabled: !relayCard.busy && !relayCard.relay.hasPair && relayServer.text.length > 0
                onClicked: DaemonDbusInterface.relayAction("host", relayServer.text, "")
            }

            FormCard.FormButtonDelegate {
                text: i18n("Copy one-time pairing code")
                visible: relayCard.relay.hasInvite === true
                onClicked: DaemonDbusInterface.relayAction("copyInvite", "", "")
            }

            FormCard.FormTextFieldDelegate {
                id: relayCode
                label: i18n("One-time pairing code")
                echoMode: TextInput.Password
                visible: !relayCard.busy && !relayCard.relay.hasPair
            }

            FormCard.FormButtonDelegate {
                text: i18n("Join with code")
                visible: relayCode.visible
                enabled: relayServer.text.length > 0 && relayCode.text.trim().length > 0
                onClicked: {
                    DaemonDbusInterface.relayAction("join", relayServer.text, relayCode.text.trim())
                    relayCode.text = ""
                }
            }

            FormCard.FormTextDelegate {
                visible: relayCard.relay.state === "verify" && !!relayCard.relay.verification
                text: i18n("Verification code: %1", relayCard.relay.verification ?? "")
            }

            FormCard.FormButtonDelegate {
                text: i18n("Approve pairing")
                visible: relayCard.relay.state === "verify" && !relayCard.relay.approved
                onClicked: DaemonDbusInterface.relayAction("approve", relayCard.relay.verification, "")
            }

            FormCard.FormButtonDelegate {
                text: i18n("Reconnect")
                visible: relayCard.relay.hasPair === true && !relayCard.busy
                onClicked: DaemonDbusInterface.relayAction("resume", "", "")
            }

            FormCard.FormButtonDelegate {
                text: relayCard.relay.hasPair ? i18n("Disconnect relay") : i18n("Cancel pairing")
                visible: relayCard.busy
                onClicked: DaemonDbusInterface.relayAction("disconnect", "", "")
            }

            FormCard.FormButtonDelegate {
                text: i18n("Forget relay device")
                visible: relayCard.relay.hasPair === true
                onClicked: DaemonDbusInterface.relayAction("forget", "", "")
            }

        }

        FormCard.FormHeader {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 2
            title: i18n("Clipboard")
        }

        FormCard.FormCard {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 2

            FormCard.FormCheckDelegate {
                text: i18n("Clipboard synchronization")
                checked: clipboardEnabledProperty.value
                onToggled: DaemonDbusInterface.setClipboardEnabled(checked)

                DBusProperty {
                    id: clipboardEnabledProperty
                    object: DaemonDbusInterface
                    read: "clipboardEnabled"
                    defaultValue: true
                }
            }

            FormCard.FormCheckDelegate {
                text: i18n("Auto-send screenshots")
                description: i18n("Send newly saved macOS screenshots to connected clipboard peers.")
                checked: relayCard.relay.screenshots === true
                onToggled: DaemonDbusInterface.relayAction("screenshots", checked ? "true" : "false", "")
            }
        }

        FormCard.FormHeader {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 2
            title: i18n("Internet Relay queue")
        }

        FormCard.FormCard {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 2

            FormCard.FormCheckDelegate {
                text: i18n("Keep latest text while offline")
                description: i18n("Save one encrypted item for up to 24 hours. Send it when you’re ready.")
                checked: relayCard.relay.offlineText === true
                onToggled: DaemonDbusInterface.relayAction("offlineText", checked ? "true" : "false", "")
            }

            FormCard.FormButtonDelegate {
                text: i18n("Send saved text")
                visible: relayCard.relay.queuedText === true
                enabled: clipboardEnabledProperty.value && relayCard.relay.state === "connected"
                onClicked: DaemonDbusInterface.relayAction("sendQueuedText", "", "")
            }

            FormCard.FormButtonDelegate {
                text: i18n("Copy saved text here")
                visible: relayCard.relay.queuedText === true
                onClicked: DaemonDbusInterface.relayAction("copyQueuedText", "", "")
            }

            FormCard.FormButtonDelegate {
                text: i18n("Clear saved text")
                visible: relayCard.relay.queuedText === true
                onClicked: DaemonDbusInterface.relayAction("clearQueuedText", "", "")
            }

            FormCard.FormTextDelegate {
                visible: relayCard.relay.queueError === true
                text: i18n("Rakshak could not update the saved clipboard item.")
            }
        }

        FormCard.FormHeader {
            visible: backendCard.visible
            title: i18nc("@title:group", "Backends")
        }

        FormCard.FormCard {
            id: backendCard
            DBusProperty {
                id: linkProvidersProperty
                object: DaemonDbusInterface
                read: "linkProviders"
                defaultValue: []
            }
            visible: linkProvidersProperty.value.length > 0 && (Qt.platform.os !== "osx" || settingsTabs.currentIndex === 1)

            Repeater {
                model: linkProvidersProperty.value

                FormCard.FormCheckDelegate {
                    required property string modelData

                    readonly property string displayName: modelData.split('|')[0]
                    readonly property string internalName: modelData.split('|')[1]

                    checked: modelData.split('|')[2] === 'enabled'
                    text: displayName

                    onToggled: DaemonDbusInterface.setLinkProviderState(internalName, checked);
                }
            }
        }

        FormCard.FormCard {
            visible: Qt.platform.os !== "osx"
            Layout.topMargin: Kirigami.Units.gridUnit

            FormCard.FormButtonDelegate {
                text: i18n("About %1", Qt.application.displayName)
                onClicked: applicationWindow().pageStack.layers.push(Qt.createComponent("org.kde.kirigamiaddons.formcard", "AboutPage"))
                icon.name: 'kdeconnect'
            }

            FormCard.FormDelegateSeparator {}

            FormCard.FormButtonDelegate {
                text: i18n("About KDE")
                onClicked: applicationWindow().pageStack.layers.push(Qt.createComponent("org.kde.kirigamiaddons.formcard", "AboutKDEPage"))
                icon.name: 'kde'
            }
        }
        ColumnLayout {
            visible: Qt.platform.os === "osx" && settingsTabs.currentIndex === 0
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: i18nc("@info Application version", "Version %1", Qt.application.version)
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: i18nc("@info In-app update availability", "Updates and downloads coming soon")
            }
        }

    }

    footer: ToolBar {
        contentItem: RowLayout {
            Item { Layout.fillWidth: true }
            Button {
                text: i18n("Close")
                display: AbstractButton.TextOnly
                onClicked: {
                    DaemonDbusInterface.setAnnouncedName(deviceNameField.text);
                    page.Kirigami.PageStack.closeDialog();
                }
            }
        }
    }
}
