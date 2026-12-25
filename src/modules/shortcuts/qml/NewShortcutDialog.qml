// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property var controller

    // Scope: Global (true) vs Only inside a specific app (false)
    property bool isGlobalScope: true
    // When Global is checked: 0 = Run Command / Script, 1 = Launch Application
    property int globalActionKind: 0

    // Command fields
    property string cmdName: ""
    property string cmdExec: ""
    property string cmdIcon: "utilities-terminal"

    // App picker (used for Launch App when global, OR Target App when app-specific!)
    property string appSearch: ""
    property var appResults: []
    property string selectedDesktopId: ""
    property string selectedAppName: ""
    property string selectedAppIcon: "application-x-executable"

    // Key capture
    property string capturedKey: ""
    property bool listening: false
    property var conflicts: []

    readonly property bool plainKeyWarning:
        !isGlobalScope && capturedKey.length > 0 && controller && controller.isPlainEditingKey(capturedKey)

    signal shortcutCreated(bool createdAsGlobal, string focusId)

    title: i18n("New Shortcut")
    modal: true
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 560, 560)
    standardButtons: Controls.Dialog.NoButton

    function openFresh(globalDefault, preselectDesktopId, preselectAppName, preselectAppIcon) {
        isGlobalScope = (globalDefault === undefined) ? true : !!globalDefault
        globalActionKind = 0
        cmdName = ""
        cmdExec = ""
        cmdIcon = "utilities-terminal"
        appSearch = ""
        selectedDesktopId = preselectDesktopId || ""
        selectedAppName = preselectAppName || ""
        selectedAppIcon = preselectAppIcon || "application-x-executable"
        capturedKey = ""
        listening = false
        conflicts = []
        appResults = controller ? controller.searchAvailableApps("") : []
        open()
    }

    function updateCandidate(keyStr) {
        capturedKey = keyStr
        if (!controller) {
            conflicts = []
        } else {
            conflicts = isGlobalScope ? controller.findConflictsForKey(keyStr, "", "")
                                      : controller.findConflictsForAppShortcut(keyStr)
        }
    }

    contentItem: ColumnLayout {
        spacing: 16

        // 1. SCOPE CARD: Simple Global checkbox vs App-Specific
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: scopeCol.implicitHeight + 22
            radius: 10
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: scopeCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Controls.CheckBox {
                        checked: root.isGlobalScope
                        text: i18n("Global shortcut (works anywhere)")
                        font.weight: Font.DemiBold
                        onToggled: {
                            root.isGlobalScope = checked
                            root.updateCandidate(root.capturedKey)
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        radius: 10
                        implicitHeight: 22
                        implicitWidth: badgeTxt.implicitWidth + 14
                        color: root.isGlobalScope
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.16)
                            : Qt.rgba(Kirigami.Theme.positiveTextColor.r,
                                      Kirigami.Theme.positiveTextColor.g,
                                      Kirigami.Theme.positiveTextColor.b, 0.16)
                        Controls.Label {
                            id: badgeTxt
                            anchors.centerIn: parent
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            color: root.isGlobalScope ? Kirigami.Theme.highlightColor : Kirigami.Theme.positiveTextColor
                            text: root.isGlobalScope ? i18n("Global") : i18n("App-Specific")
                        }
                    }
                }

                Controls.Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: root.isGlobalScope
                        ? i18n("Triggers anywhere across Plasma — run a command, script, or launch an application.")
                        : i18n("Only triggers while the selected application is focused. You can reuse the same hotkey across different apps.")
                }
            }
        }

        // 2. ACTION KIND (only shown in Global mode: Run Command vs Launch App)
        RowLayout {
            Layout.fillWidth: true
            visible: root.isGlobalScope
            spacing: 8

            Repeater {
                model: [
                    { idx: 0, label: i18n("Run Command / Script"), icon: "utilities-terminal" },
                    { idx: 1, label: i18n("Launch Application"), icon: "application-x-executable" }
                ]
                delegate: Controls.AbstractButton {
                    id: kindBtn
                    required property var modelData
                    readonly property bool selected: root.globalActionKind === modelData.idx
                    Layout.fillWidth: true
                    implicitHeight: 36
                    onClicked: root.globalActionKind = modelData.idx

                    background: Rectangle {
                        radius: 8
                        color: kindBtn.selected
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.16)
                            : "transparent"
                        border.width: 1
                        border.color: kindBtn.selected
                            ? Kirigami.Theme.highlightColor
                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.16)
                    }

                    contentItem: RowLayout {
                        spacing: 8
                        Item { Layout.fillWidth: true }
                        Kirigami.Icon {
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                            source: kindBtn.modelData.icon
                        }
                        Controls.Label {
                            text: kindBtn.modelData.label
                            textFormat: Text.PlainText
                            font.weight: kindBtn.selected ? Font.DemiBold : Font.Normal
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }
        }

        // 3A. TARGET APP PICKER (shown when App-Specific OR when Global + Launch App)
        ColumnLayout {
            Layout.fillWidth: true
            visible: !root.isGlobalScope || root.globalActionKind === 1
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                Controls.Label {
                    text: root.isGlobalScope ? i18n("Application to launch") : i18n("Active only inside app")
                    font.weight: Font.Medium
                }
                Item { Layout.fillWidth: true }
                RowLayout {
                    visible: root.selectedAppName.length > 0
                    spacing: 6
                    Kirigami.Icon {
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        source: root.selectedAppIcon
                    }
                    Controls.Label {
                        text: root.selectedAppName
                        textFormat: Text.PlainText
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.highlightColor
                    }
                }
            }

            Kirigami.SearchField {
                Layout.fillWidth: true
                placeholderText: i18n("Search installed apps (e.g. LibreWolf, Blender, Konsole, Steam)…")
                text: root.appSearch
                onTextChanged: {
                    root.appSearch = text
                    root.appResults = root.controller ? root.controller.searchAvailableApps(text) : []
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: root.isGlobalScope ? 170 : 128
                radius: 8
                color: Kirigami.Theme.alternateBackgroundColor
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.12)

                ListView {
                    anchors.fill: parent
                    anchors.margins: 4
                    clip: true
                    spacing: 2
                    model: root.appResults
                    Controls.ScrollBar.vertical: Controls.ScrollBar {}

                    delegate: Controls.AbstractButton {
                        id: appRow
                        required property var modelData
                        readonly property bool picked: root.selectedDesktopId === modelData.desktopId
                        width: ListView.view.width - 8
                        implicitHeight: 36
                        onClicked: {
                            root.selectedDesktopId = modelData.desktopId
                            root.selectedAppName = modelData.name
                            root.selectedAppIcon = modelData.iconName
                        }
                        background: Rectangle {
                            radius: 6
                            color: appRow.picked
                                ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                          Kirigami.Theme.highlightColor.g,
                                          Kirigami.Theme.highlightColor.b, 0.2)
                                : (appRow.hovered
                                    ? Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.06)
                                    : "transparent")
                        }
                        contentItem: RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 10
                            Kirigami.Icon {
                                Layout.preferredWidth: 22
                                Layout.preferredHeight: 22
                                source: appRow.modelData.iconName
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: appRow.modelData.name
                                textFormat: Text.PlainText
                                font.weight: appRow.picked ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                text: appRow.modelData.primaryCategory
                                textFormat: Text.PlainText
                                font.pixelSize: 11
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }
                    }
                }
            }
        }

        // 3B. COMMAND DETAILS (shown when App-Specific OR when Global + Run Command)
        ColumnLayout {
            Layout.fillWidth: true
            visible: !root.isGlobalScope || root.globalActionKind === 0
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Shortcut name"); font.weight: Font.Medium }
                    Controls.TextField {
                        Layout.fillWidth: true
                        placeholderText: root.isGlobalScope
                            ? i18n("e.g. Open Downloads, Restart Plasma")
                            : i18n("e.g. Quick Export, Toggle Profile")
                        text: root.cmdName
                        onTextEdited: root.cmdName = text
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Controls.Label { text: i18n("Command or script"); font.weight: Font.Medium }
                Controls.TextField {
                    Layout.fillWidth: true
                    font.family: "monospace"
                    placeholderText: "e.g. dolphin ~/Downloads or /home/user/bin/script.sh"
                    text: root.cmdExec
                    onTextEdited: root.cmdExec = text
                }
            }
        }

        // 4. KEYCAP RECORDER
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Controls.Label {
                text: i18n("Hotkey")
                font.weight: Font.Medium
            }

            Rectangle {
                id: keyPad
                Layout.fillWidth: true
                implicitHeight: 68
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
                    if (!root.listening) return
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
                        keyPad.forceActiveFocus()
                    }
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 5

                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 5
                        visible: root.capturedKey.length > 0

                        Repeater {
                            model: root.controller.keyParts(root.capturedKey)
                            delegate: Rectangle {
                                required property string modelData
                                radius: 5
                                implicitHeight: 26
                                implicitWidth: capText.implicitWidth + 16
                                color: Kirigami.Theme.backgroundColor
                                border.width: 1
                                border.color: Kirigami.Theme.highlightColor
                                Controls.Label {
                                    id: capText
                                    anchors.centerIn: parent
                                    text: modelData
                                    font.family: "monospace"
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 12
                                }
                            }
                        }
                    }

                    Controls.Label {
                        Layout.alignment: Qt.AlignHCenter
                        font.pixelSize: 12
                        color: root.listening ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        text: root.listening
                            ? i18n("Press your key combination now (Esc to cancel)…")
                            : (root.capturedKey.length > 0
                                ? i18n("Click to record a different hotkey")
                                : i18n("Click here and press your hotkey (e.g. Meta+Alt+D)"))
                    }
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: root.conflicts.length > 0
                type: Kirigami.MessageType.Warning
                text: i18n("Conflicts with global shortcut: %1", root.conflicts.join(" · "))
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: root.plainKeyWarning
                type: Kirigami.MessageType.Warning
                text: i18n("On Wayland, KWin intercepts app-scoped keys before checking the active app — prefer Meta+…, Ctrl+Alt+…, or F-keys instead of plain typing keys.")
            }
        }

        // FOOTER
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Controls.Button {
                text: i18n("Clear Key")
                visible: root.capturedKey.length > 0
                onClicked: {
                    root.listening = false
                    root.updateCandidate("")
                }
            }

            Item { Layout.fillWidth: true }

            Controls.Button {
                text: i18n("Cancel")
                onClicked: root.close()
            }

            Controls.Button {
                text: i18n("Create Shortcut")
                icon.name: "list-add"
                highlighted: true
                enabled: root.isGlobalScope
                    ? (root.globalActionKind === 0
                        ? (root.cmdName.trim().length > 0 && root.cmdExec.trim().length > 0)
                        : (root.selectedDesktopId.length > 0 && root.capturedKey.length > 0))
                    : (root.cmdName.trim().length > 0 && root.cmdExec.trim().length > 0
                        && root.selectedDesktopId.length > 0 && root.capturedKey.length > 0)
                onClicked: {
                    var ok = false
                    if (root.isGlobalScope) {
                        if (root.globalActionKind === 0) {
                            ok = root.controller.createCommandShortcut(
                                root.cmdName, root.cmdExec, root.cmdIcon, root.capturedKey)
                            if (ok) root.shortcutCreated(true, "group:commands")
                        } else {
                            ok = root.controller.createAppShortcut(root.selectedDesktopId, root.capturedKey)
                            if (ok) root.shortcutCreated(true, root.selectedDesktopId)
                        }
                    } else {
                        ok = root.controller.createAppScopedShortcut(
                            root.cmdName, root.cmdExec, root.selectedAppIcon,
                            root.selectedDesktopId, root.selectedAppName, root.capturedKey)
                        if (ok) root.shortcutCreated(false, root.selectedDesktopId)
                    }
                    if (ok) root.close()
                }
            }
        }
    }
}
