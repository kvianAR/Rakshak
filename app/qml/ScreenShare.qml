// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kdeconnect

Kirigami.Page {
    id: root
    title: i18n("Screen Sharing")
    property QtObject pluginInterface
    property QtObject device
    property string frame: ""
    property bool controlPanelOpen: false

    PluginChecker {
        id: remoteControl
        device: root.device
        pluginName: "remotecontrol"
    }

    DBusProperty {
        id: state
        object: root.pluginInterface
        read: "sessionState"
        defaultValue: "idle"
        onValueChanged: {
            if (value !== "viewing") {
                root.frame = "";
                root.controlPanelOpen = false;
            }
        }
    }

    DBusProperty {
        id: sharingAllowed
        object: root.pluginInterface
        read: "sharingAllowed"
        defaultValue: false
    }

    DBusProperty {
        id: displays
        object: root.pluginInterface
        read: "displays"
        change: ""
        defaultValue: []
    }

    Connections {
        target: root.pluginInterface
        function onFrameReceived(jpeg) {
            if (state.value === "viewing" && root.visible) {
                root.frame = "data:image/jpeg;base64," + jpeg;
            }
        }
    }

    Component.onDestruction: {
        if (state.value === "viewing" || state.value === "requested") {
            root.pluginInterface.stop();
        }
    }

    ColumnLayout {
        anchors.fill: parent

        Controls.CheckBox {
            text: i18n("Allow this device to request to view my screen")
            checked: sharingAllowed.value
            onToggled: root.pluginInterface.setSharingAllowed(checked)
        }

        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: {
                switch (state.value) {
                case "requested": return i18n("Waiting for approval on the other Mac")
                case "pending": return i18n("%1 wants to view your screen", root.device.name)
                case "viewing": return i18n("Viewing %1", root.device.name)
                case "sharing": return i18n("Sharing your screen with %1", root.device.name)
                case "permission": return i18n("Enable Screen Recording for the Rakshak daemon in System Settings, then request again.")
                case "capture-error": return i18n("Screen capture failed. Check Screen Recording permission and the selected display.")
                case "disconnected": return i18n("The device disconnected.")
                case "expired": return i18n("The screen sharing request or session expired.")
                case "denied": return i18n("Screen sharing permission was turned off.")
                case "ended": return i18n("The other Mac ended the request or session.")
                default: return i18n("Screen sharing starts in view-only mode. The receiving Mac can grant keyboard and mouse separately.")
                }
            }
        }

        RowLayout {
            visible: state.value === "pending"

            Controls.ComboBox {
                id: selectedDisplay
                model: displays.value
                Accessible.name: i18n("Display")
            }
            Controls.ComboBox {
                id: quality
                model: ["480p", "720p", "1080p"]
                Accessible.name: i18n("Quality")
            }
            Controls.ComboBox {
                id: framerate
                model: ["15 FPS", "30 FPS"]
                Accessible.name: i18n("Frame rate")
            }
            Controls.Button {
                text: i18n("Accept")
                enabled: selectedDisplay.currentIndex >= 0
                onClicked: root.pluginInterface.allow(selectedDisplay.currentIndex, [480, 720, 1080][quality.currentIndex], [15, 30][framerate.currentIndex])
            }
        }

        RowLayout {
            Controls.Button {
                text: i18n("Request screen access")
                visible: !["requested", "pending", "sharing", "viewing"].includes(state.value)
                onClicked: root.pluginInterface.request()
            }
            Controls.Button {
                text: state.value === "pending" ? i18n("Deny") : i18n("Stop")
                visible: ["pending", "requested", "sharing", "viewing"].includes(state.value)
                onClicked: root.pluginInterface.stop()
            }
            Controls.Button {
                text: root.controlPanelOpen ? i18n("Hide remote controls") : i18n("Show remote controls")
                visible: state.value === "viewing" && remoteControl.available
                onClicked: root.controlPanelOpen = !root.controlPanelOpen
            }
            Controls.Button {
                text: applicationWindow().visibility === Window.FullScreen ? i18n("Windowed") : i18n("Full screen")
                visible: state.value === "viewing"
                onClicked: {
                    const window = applicationWindow();
                    if (window.visibility === Window.FullScreen) {
                        window.showNormal();
                    } else {
                        window.showFullScreen();
                    }
                }
            }
        }

        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true

            Image {
                Layout.fillHeight: true
                Layout.fillWidth: true
                source: root.frame
                cache: false
                fillMode: Image.PreserveAspectFit
            }

            Loader {
                id: mousepadPanel
                Layout.fillHeight: true
                Layout.preferredWidth: Math.min(root.width * 0.42, Kirigami.Units.gridUnit * 22)
                visible: active
                active: root.controlPanelOpen && state.value === "viewing"

                onActiveChanged: {
                    if (active && source.toString().length === 0) {
                        const control = RemoteControlDbusInterfaceFactory.create(root.device.id());
                        setSource(Qt.resolvedUrl("mousepad.qml"), {pluginInterface: control, device: root.device});
                    }
                }
            }
        }
    }
}
