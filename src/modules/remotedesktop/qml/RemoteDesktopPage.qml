// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    property string bannerMessage: ""
    property bool bannerIsError: false

    readonly property var monitors: controller.monitors
    readonly property string mode: controller.mode
    readonly property var shownMonitor: monitors.find(m => m.shown) ?? null

    /// Asks first if a running server has to restart for this.
    function chooseMode(mode, monitor) {
        if (controller.needsRestart(mode)) {
            restartDialog.mode = mode
            restartDialog.monitor = monitor
            restartDialog.open()
        } else {
            controller.setMode(mode, monitor)
        }
    }

    function chooseMonitor(name) {
        if (mode === "one") {
            controller.showMonitor(name)
        } else {
            chooseMode("one", name)
        }
    }

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: root.controller.refresh()
    }

    component Card: Rectangle {
        default property alias content: cardColumn.data

        Layout.fillWidth: true
        implicitHeight: cardColumn.implicitHeight + 32
        radius: 10
        color: Kirigami.Theme.alternateBackgroundColor
        border.width: 1
        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.12)

        ColumnLayout {
            id: cardColumn
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12
        }
    }

    component Hint: Controls.Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Kirigami.Theme.disabledTextColor
    }

    component MonitorButton: Controls.AbstractButton {
        id: monitorButton

        required property var modelData
        readonly property bool highlighted: root.mode === "one" && modelData.shown

        readonly property string status: {
            if (root.mode === "each") {
                return modelData.port > 0 ? i18n("Port %1", modelData.port) : i18n("Port already in use")
            }
            if (root.mode === "one") {
                return modelData.shown ? i18n("Shown to viewers") : i18n("Click to show this one")
            }
            return i18n("Click to show only this one")
        }

        text: modelData.label
        enabled: root.controller.installed && !root.controller.busy
        hoverEnabled: root.mode !== "each"
        Accessible.name: i18n("%1 (%2): %3", modelData.label, modelData.name, status)
        onClicked: {
            if (root.mode !== "each" && !highlighted) {
                root.chooseMonitor(modelData.name)
            }
        }

        background: Rectangle {
            radius: 8
            color: monitorButton.highlighted
                ? Qt.alpha(Kirigami.Theme.highlightColor, 0.22)
                : Qt.alpha(Kirigami.Theme.textColor, monitorButton.hovered ? 0.12 : 0.06)
            border.width: monitorButton.highlighted || monitorButton.visualFocus ? 2 : 1
            border.color: monitorButton.highlighted || monitorButton.visualFocus
                ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.25)
        }

        contentItem: Item {
            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 16
                spacing: 2

                Controls.Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    font.weight: Font.DemiBold
                    text: monitorButton.modelData.label
                    textFormat: Text.PlainText
                }

                Controls.Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    color: Kirigami.Theme.disabledTextColor
                    text: monitorButton.modelData.name
                    textFormat: Text.PlainText
                }

                Controls.Label {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    color: monitorButton.highlighted ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                    text: monitorButton.status
                }

                Controls.Label {
                    visible: monitorButton.modelData.viewers.length > 0
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    color: Kirigami.Theme.positiveTextColor
                    text: i18n("Connected: %1", monitorButton.modelData.viewers.join(", "))
                    textFormat: Text.PlainText
                }
            }
        }
    }

    component ModeButton: Controls.Button {
        required property string value

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        checkable: true
        checked: root.mode === value
        enabled: root.controller.installed && !root.controller.busy
        // The controller decides, so a refused or cancelled change must not leave this button checked
        onClicked: {
            checked = Qt.binding(() => root.mode === value)
            if (root.mode !== value) {
                root.chooseMode(value, "")
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            Layout.bottomMargin: 14
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Remote Desktop")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    Layout.fillWidth: true
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    text: i18n("Choose which monitor people see when they connect to this PC")
                }
            }

            Controls.BusyIndicator {
                visible: root.controller.busy
                implicitWidth: 28
                implicitHeight: 28
            }

            Controls.Button {
                visible: root.controller.installed
                text: i18n("Server Settings…")
                icon.name: "configure"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Turn the server on or off and choose who can sign in")
                onClicked: root.controller.openServerSettings()
            }
        }

        Controls.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                x: 26
                width: scroll.availableWidth - 52
                spacing: 16

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: root.bannerMessage.length > 0
                    text: root.bannerMessage
                    type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
                    showCloseButton: true
                    onVisibleChanged: {
                        if (!visible) root.bannerMessage = ""
                    }
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: !root.controller.installed
                    type: Kirigami.MessageType.Warning
                    text: i18n("Plasma's RDP server is not installed. Install the package “krdp” first.")
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: root.controller.installed && !root.controller.serverRunning && !root.controller.busy
                    text: i18n("The RDP server is off. Your choice here applies when you turn it on in Server Settings.")
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: root.controller.serverRunning && root.mode !== "plasma"
                        && !root.controller.switchRunning && !root.controller.busy
                    type: Kirigami.MessageType.Warning
                    text: i18n("The server has not picked up this setting yet. Restarting it disconnects everyone once.")
                    actions: Kirigami.Action {
                        text: i18n("Restart Server")
                        icon.name: "view-refresh"
                        onTriggered: root.controller.restartServer()
                    }
                }

                Card {
                    Item {
                        id: picture

                        readonly property real deskLeft: Math.min(...root.monitors.map(m => m.x))
                        readonly property real deskTop: Math.min(...root.monitors.map(m => m.y))
                        readonly property real spanX: Math.max(...root.monitors.map(m => m.x + m.width)) - deskLeft
                        readonly property real spanY: Math.max(...root.monitors.map(m => m.y + m.height)) - deskTop
                        readonly property real ratio: Math.min(width / spanX, 260 / spanY)

                        Layout.fillWidth: true
                        implicitHeight: root.monitors.length > 0 ? spanY * ratio : 0

                        Repeater {
                            model: root.monitors

                            MonitorButton {
                                x: (picture.width - picture.spanX * picture.ratio) / 2
                                   + (modelData.x - picture.deskLeft) * picture.ratio + 3
                                y: (modelData.y - picture.deskTop) * picture.ratio + 3
                                width: modelData.width * picture.ratio - 6
                                height: modelData.height * picture.ratio - 6
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        ModeButton {
                            value: "one"
                            text: i18n("One Monitor")
                        }

                        ModeButton {
                            value: "each"
                            text: i18n("Each Monitor Separately")
                        }

                        ModeButton {
                            value: "plasma"
                            text: i18n("All in One Picture")
                        }
                    }

                    Hint {
                        text: {
                            if (root.mode === "one") {
                                return i18n("Viewers see the highlighted monitor. Click another one to swap, even while someone is connected.")
                            }
                            if (root.mode === "each") {
                                return i18n("Every monitor has its own port. Connect once per monitor to see them side by side. Your firewall has to allow each port.")
                            }
                            return i18n("Plasma's default. With several monitors, viewers see all of them side by side in one small picture.")
                        }
                    }
                }

                Card {
                    visible: root.mode === "one" && root.monitors.length > 1

                    Kirigami.Heading {
                        level: 3
                        text: i18n("Swap while connected")
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Controls.Button {
                            text: i18n("Show Next Monitor")
                            icon.name: "go-next"
                            enabled: root.controller.switchRunning
                            onClicked: root.controller.showNextMonitor()
                        }

                        Item { Layout.fillWidth: true }

                        Controls.Label {
                            text: i18n("Shortcut")
                        }

                        Controls.Button {
                            enabled: root.controller.switchRunning
                            text: root.controller.shortcut || i18n("None")
                            icon.name: "input-keyboard"
                            Accessible.name: i18n("Change the shortcut, now %1", text)
                            onClicked: shortcutDialog.open()
                        }
                    }

                    Hint {
                        text: i18n("The shortcut also works from the other computer. A swap cuts the connection for a moment and the viewer connects again by itself. If it closes instead, turn on automatic reconnecting there (FreeRDP: +auto-reconnect).")
                    }
                }

                Item { implicitHeight: 4 }
            }
        }
    }

    Controls.Dialog {
        id: restartDialog

        property string mode
        property string monitor

        title: i18n("Restart the RDP server?")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: 440
        onAccepted: root.controller.setMode(mode, monitor)

        contentItem: Controls.Label {
            wrapMode: Text.WordWrap
            text: i18n("The server has to restart once for this change. Anyone connected right now, including you if you are using this PC remotely, is disconnected and has to connect again.")
        }

        footer: Controls.DialogButtonBox {
            Controls.Button {
                text: i18n("Restart Server")
                icon.name: "view-refresh"
                Controls.DialogButtonBox.buttonRole: Controls.DialogButtonBox.AcceptRole
            }
            Controls.Button {
                text: i18n("Cancel")
                icon.name: "dialog-cancel"
                Controls.DialogButtonBox.buttonRole: Controls.DialogButtonBox.RejectRole
            }
        }
    }

    Controls.Dialog {
        id: shortcutDialog

        title: i18n("Shortcut for the Next Monitor")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: 420
        standardButtons: Controls.Dialog.Cancel
        onOpened: captureBox.forceActiveFocus()

        contentItem: Rectangle {
            id: captureBox
            implicitHeight: 64
            radius: 8
            focus: true
            color: Qt.alpha(Kirigami.Theme.highlightColor, 0.14)
            border.width: 2
            border.color: Kirigami.Theme.highlightColor

            Controls.Label {
                anchors.centerIn: parent
                text: i18n("Press the new keys, or Escape to cancel")
            }

            Keys.onPressed: event => {
                event.accepted = true
                if (event.key === Qt.Key_Escape) {
                    shortcutDialog.close()
                    return
                }
                const keys = root.controller.formatKeyEvent(event.key, event.modifiers)
                if (keys) {
                    root.controller.setShortcut(keys)
                    shortcutDialog.close()
                }
            }
        }
    }
}
