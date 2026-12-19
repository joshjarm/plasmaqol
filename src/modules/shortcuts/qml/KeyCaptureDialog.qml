// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property var controller
    property string componentId: ""
    property string componentName: ""
    property string actionId: ""
    property string actionName: ""
    property string defaultKeysLabel: ""
    property string capturedKey: ""
    property bool listening: false
    property var conflicts: []

    title: i18n("Edit Shortcut")
    modal: true
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 480, 480)
    standardButtons: Controls.Dialog.NoButton

    function openForAction(compId, compName, actId, actName, activeKeys, defLabel) {
        componentId = compId
        componentName = compName
        actionId = actId
        actionName = actName
        defaultKeysLabel = defLabel || i18n("None")
        capturedKey = (activeKeys && activeKeys.length > 0) ? activeKeys[0] : ""
        conflicts = capturedKey.length > 0 && controller
            ? controller.findConflictsForKey(capturedKey, componentId, actionId)
            : []
        listening = true
        open()
        captureBox.forceActiveFocus()
    }

    function updateCandidate(keyStr) {
        capturedKey = keyStr
        conflicts = keyStr.length > 0 && controller
            ? controller.findConflictsForKey(keyStr, componentId, actionId)
            : []
    }

    contentItem: ColumnLayout {
        spacing: 14

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Controls.Label {
                text: root.actionName
                font.weight: Font.DemiBold
                font.pixelSize: 15
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Controls.Label {
                text: i18n("%1 · Default: %2", root.componentName, root.defaultKeysLabel)
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
                Layout.fillWidth: true
            }
        }

        // Interactive key-capture pad
        Rectangle {
            id: captureBox
            Layout.fillWidth: true
            implicitHeight: 82
            radius: 8
            focus: root.opened && root.listening
            color: root.listening
                ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                          Kirigami.Theme.highlightColor.g,
                          Kirigami.Theme.highlightColor.b, 0.14)
                : Kirigami.Theme.alternateBackgroundColor
            border.width: root.listening ? 2 : 1
            border.color: root.listening
                ? Kirigami.Theme.highlightColor
                : Qt.rgba(Kirigami.Theme.textColor.r,
                          Kirigami.Theme.textColor.g,
                          Kirigami.Theme.textColor.b, 0.18)

            Keys.onPressed: function(event) {
                if (!root.listening) {
                    return
                }
                if (event.key === Qt.Key_Escape && event.modifiers === Qt.NoModifier) {
                    root.listening = false
                    event.accepted = true
                    return
                }
                var formatted = root.controller ? root.controller.formatKeyEvent(event.key, event.modifiers) : ""
                if (formatted.length > 0) {
                    root.updateCandidate(formatted)
                    root.listening = false
                }
                event.accepted = true
            }

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    root.listening = true
                    captureBox.forceActiveFocus()
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 4

                Controls.Label {
                    Layout.alignment: Qt.AlignHCenter
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    font.family: root.capturedKey.length > 0 ? "monospace" : ""
                    text: root.capturedKey.length > 0 ? root.capturedKey : i18n("Unassigned")
                }

                Controls.Label {
                    Layout.alignment: Qt.AlignHCenter
                    font.pixelSize: 12
                    color: root.listening ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                    text: root.listening
                        ? i18n("Press your new key combination now (Esc to stop listening)…")
                        : i18n("Click here to record a new key combination")
                }
            }
        }

        // Real-time conflict warning
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: root.conflicts.length > 0
            type: Kirigami.MessageType.Warning
            text: i18n("Conflicts with: %1", root.conflicts.join(" · "))
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Controls.Button {
                text: i18n("Clear")
                icon.name: "edit-clear"
                onClicked: {
                    root.listening = false
                    root.updateCandidate("")
                }
            }

            Controls.Button {
                text: i18n("Reset default")
                icon.name: "edit-undo"
                onClicked: {
                    root.controller.resetShortcutToDefault(root.componentId, root.actionId)
                    root.close()
                }
            }

            Item { Layout.fillWidth: true }

            Controls.Button {
                text: i18n("Cancel")
                onClicked: root.close()
            }

            Controls.Button {
                text: i18n("Apply")
                icon.name: "dialog-ok-apply"
                onClicked: {
                    var keys = root.capturedKey.length > 0 ? [root.capturedKey] : []
                    root.controller.setShortcut(root.componentId, root.actionId, keys)
                    root.close()
                }
            }
        }
    }
}
