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
                label: i18n("Manual peers")
                text: DaemonDbusInterface.customDevices.join(", ")
                onAccepted: {
                    const hosts = text.split(/[,\s]+/).filter(host => host.length > 0);
                    DaemonDbusInterface.setCustomDevices(hosts);
                }
                placeholderText: i18n("Tailnet IP or full MagicDNS name")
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
