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

    ColumnLayout
    {

        FormCard.FormCard {
            Layout.topMargin: Kirigami.Units.gridUnit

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
            visible: Qt.platform.os === "osx"
            title: i18nc("@title:group", "Connection")
        }

        FormCard.FormCard {
            visible: Qt.platform.os === "osx"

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
            visible: Qt.platform.os === "osx"
            title: i18nc("@title:group", "Private network inside Rakshak")
        }

        FormCard.FormCard {
            visible: Qt.platform.os === "osx"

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
            title: i18nc("@title:group", "Backends")
        }

        FormCard.FormCard {
            DBusProperty {
                id: linkProvidersProperty
                object: DaemonDbusInterface
                read: "linkProviders"
                defaultValue: []
            }
            visible: linkProvidersProperty.value.length > 0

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
            visible: Qt.platform.os === "osx"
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
