// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property var controller
    // "global" | "kxmlgui" | "scoped"
    property string targetMode: "global"
    property string componentId: ""
    property string componentName: ""
    property string actionId: ""
    property string actionName: ""
    property string defaultKeysLabel: ""
    property string rcFilePath: ""
    property string scopedShortcutId: ""
    property string capturedKey: ""
    property var otherKeys: [] // Further keys of the same action. This dialog changes only the first one.
    property bool listening: false
    property var conflicts: []

    readonly property bool plainKeyWarn:
        targetMode === "scoped" && capturedKey.length > 0 && controller && controller.isPlainEditingKey(capturedKey)

    signal localUpdated()

    title: i18n("Set Shortcut")
    modal: true
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 480, 480)
    standardButtons: Controls.Dialog.NoButton

    function openForAction(compId, compName, actId, actName, activeKeys, defLabel) {
        targetMode = "global"
        componentId = compId
        componentName = compName
        actionId = actId
        actionName = actName
        defaultKeysLabel = defLabel || i18n("None")
        rcFilePath = ""
        scopedShortcutId = ""
        updateCandidate((activeKeys && activeKeys.length > 0) ? activeKeys[0] : "")
        otherKeys = activeKeys ? activeKeys.slice(1) : []
        listening = true
        open()
        captureBox.forceActiveFocus()
    }

    function openForKXmlGui(appName, rcPath, actId, actName, currentKey) {
        targetMode = "kxmlgui"
        componentId = ""
        componentName = appName
        actionId = actId
        actionName = actName
        defaultKeysLabel = i18n("App default")
        rcFilePath = rcPath
        scopedShortcutId = ""
        updateCandidate(currentKey || "")
        listening = true
        open()
        captureBox.forceActiveFocus()
    }

    function openForScoped(shortcutId, appName, actName, currentKey) {
        targetMode = "scoped"
        componentId = ""
        componentName = appName
        actionId = ""
        actionName = actName
        defaultKeysLabel = ""
        rcFilePath = ""
        scopedShortcutId = shortcutId
        updateCandidate(currentKey || "")
        listening = true
        open()
        captureBox.forceActiveFocus()
    }

    function updateCandidate(keyStr) {
        capturedKey = keyStr
        if (targetMode === "kxmlgui" || !controller) {
            conflicts = []
        } else if (targetMode === "scoped") {
            conflicts = controller.findConflictsForAppShortcut(keyStr)
        } else {
            conflicts = controller.findConflictsForKey(keyStr, componentId, actionId)
        }
    }

    contentItem: ColumnLayout {
        spacing: 14

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Controls.Label {
                text: root.actionName
                textFormat: Text.PlainText
                font.weight: Font.DemiBold
                font.pixelSize: 15
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Controls.Label {
                text: root.targetMode === "kxmlgui"
                    ? i18n("%1 · Local in-app shortcut (never affects other apps)", root.componentName)
                    : (root.targetMode === "scoped"
                        ? i18n("%1 · App-specific command shortcut", root.componentName)
                        : i18n("%1 · Default: %2", root.componentName, root.defaultKeysLabel))
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
                Layout.fillWidth: true
            }
        }

        // Interactive tactile key-capture pad
        Rectangle {
            id: captureBox
            Layout.fillWidth: true
            implicitHeight: 84
            radius: 10
            focus: root.opened && root.listening
            color: root.listening
                ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                          Kirigami.Theme.highlightColor.g,
                          Kirigami.Theme.highlightColor.b, 0.12)
                : Kirigami.Theme.alternateBackgroundColor
            border.width: root.listening ? 2 : 1
            border.color: root.listening
                ? Kirigami.Theme.highlightColor
                : Qt.rgba(Kirigami.Theme.textColor.r,
                          Kirigami.Theme.textColor.g,
                          Kirigami.Theme.textColor.b, 0.16)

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
                spacing: 6

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 5
                    visible: root.capturedKey.length > 0

                    Repeater {
                        model: root.controller.keyParts(root.capturedKey)
                        delegate: Rectangle {
                            required property string modelData
                            radius: 5
                            implicitHeight: 28
                            implicitWidth: keyLbl.implicitWidth + 16
                            color: Kirigami.Theme.backgroundColor
                            border.width: 1
                            border.color: Kirigami.Theme.highlightColor
                            Controls.Label {
                                id: keyLbl
                                anchors.centerIn: parent
                                text: modelData
                                font.family: "monospace"
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }

                Controls.Label {
                    visible: root.capturedKey.length === 0
                    Layout.alignment: Qt.AlignHCenter
                    font.pixelSize: 14
                    font.weight: Font.Medium
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Unassigned")
                }

                Controls.Label {
                    Layout.alignment: Qt.AlignHCenter
                    font.pixelSize: 12
                    color: root.listening ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                    text: root.listening
                        ? i18n("Press your new key combination now (Esc to pause)…")
                        : i18n("Click here to record a different key combination")
                }
            }
        }

        // Every key of a global action or app-specific command is global to KDE
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: root.conflicts.length > 0
            type: Kirigami.MessageType.Warning
            text: i18n("Conflicts with: %1", root.conflicts.join(" · "))
        }

        // Wayland plain-key warning (App-Scoped mode)
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: root.plainKeyWarn
            type: Kirigami.MessageType.Warning
            text: i18n("Tip: On Wayland, KWin intercepts app-scoped keys globally before checking the active app. Prefer Meta+…, Ctrl+Alt+…, or F-keys instead of plain typing keys.")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Controls.Button {
                visible: root.targetMode !== "scoped"
                text: root.targetMode === "kxmlgui" ? i18n("Reset to App Default") : i18n("Clear")
                icon.name: root.targetMode === "kxmlgui" ? "edit-undo" : "edit-clear"
                onClicked: {
                    root.listening = false
                    root.updateCandidate("")
                }
            }

            Controls.Button {
                visible: root.targetMode === "global"
                text: i18n("Reset Default")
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
                highlighted: true
                enabled: root.targetMode !== "scoped" || root.capturedKey.length > 0
                onClicked: {
                    if (root.targetMode === "global") {
                        const keys = root.capturedKey.length > 0 ? [root.capturedKey].concat(root.otherKeys) : []
                        root.controller.setShortcut(root.componentId, root.actionId, keys)
                    } else if (root.targetMode === "kxmlgui") {
                        root.controller.setKXmlGuiShortcut(root.rcFilePath, root.actionId, root.capturedKey)
                        root.localUpdated()
                    } else if (root.targetMode === "scoped") {
                        root.controller.updateAppScopedShortcutKey(root.scopedShortcutId, root.capturedKey)
                        root.localUpdated()
                    }
                    root.close()
                }
            }
        }
    }
}
