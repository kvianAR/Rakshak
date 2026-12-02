// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

import QtQuick
import QtQuick.Controls
import org.kde.kirigami as Kirigami
import org.kde.kdeconnect

Kirigami.ScrollablePage {
    id: root
    property string device

    KdeConnectPluginConfig {
        id: config
        deviceId: root.device
        pluginName: "kdeconnect_mousepad"
    }

    Kirigami.FormLayout {
        CheckBox {
            id: keyboard
            text: i18n("Allow this device to use the keyboard")
            Component.onCompleted: checked = config.getBool("rakshakKeyboard", false)
            onClicked: config.set("rakshakKeyboard", checked)
        }
        CheckBox {
            id: mouse
            text: i18n("Allow this device to use the mouse")
            Component.onCompleted: checked = config.getBool("rakshakMouse", false)
            onClicked: config.set("rakshakMouse", checked)
        }
        Label {
            text: i18n("Remote input requires macOS Accessibility permission for the Rakshak daemon.")
            wrapMode: Text.WordWrap
        }
    }
}
