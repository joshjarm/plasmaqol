// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    property string bannerMessage: ""
    property bool bannerIsError: false
    property bool showSnippetPreview: false

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
    }

    Shortcut {
        sequences: [StandardKey.New]
        onActivated: editDialog.openNew()
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: root.controller.refresh()
    }

    FileDialog {
        id: exportDialog
        title: i18n("Export Terminal & Keys Configuration")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [i18n("PlasmaQoL Terminal profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.exportToFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18n("Exported %1 Konsole profiles & shell helpers to %2.", res.count, res.path)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Export failed.")
                root.bannerIsError = true
            }
        }
    }

    FileDialog {
        id: importDialog
        title: i18n("Import Terminal & Keys Configuration")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL Terminal profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.importFromFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18np("Imported 1 Konsole profile and shell helper settings.",
                                           "Imported %1 Konsole profiles and shell helper settings.",
                                           res.applied)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Import failed.")
                root.bannerIsError = true
            }
        }
    }

    EditKonsoleProfileDialog {
        id: editDialog
        controller: root.controller
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Page header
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
                    text: i18n("Terminal & Keys")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("Manage Konsole profiles and safe Readline / Bash keybinding helpers")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.Button {
                text: i18n("New Profile")
                icon.name: "list-add"
                highlighted: true
                onClicked: editDialog.openNew()
            }

            Controls.ToolButton {
                id: ioBtn
                icon.name: "document-export"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Export or import Terminal & Keys setup")
                onClicked: ioMenu.popup(ioBtn, 0, ioBtn.height)

                Controls.Menu {
                    id: ioMenu
                    Controls.MenuItem {
                        text: i18n("Export profiles & keybind helpers to JSON…")
                        icon.name: "document-export"
                        onTriggered: exportDialog.open()
                    }
                    Controls.MenuItem {
                        text: i18n("Import profiles & keybind helpers from JSON…")
                        icon.name: "document-import"
                        onTriggered: importDialog.open()
                    }
                }
            }

            Controls.ToolButton {
                icon.name: "view-refresh"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Rescan Konsole profiles & shell rc files (F5)")
                onClicked: root.controller.refresh()
            }
        }

        // Inline banner
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: visible ? 10 : 0
            visible: root.bannerMessage.length > 0
            text: root.bannerMessage
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) root.bannerMessage = ""
            }
        }

        // Main scrollable content
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 14

                // 1) Konsole Profiles Card
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: profCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: profCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "utilities-terminal-symbolic"
                            }

                            Controls.Label {
                                text: i18n("Konsole Profiles (%1)", root.controller.profileCount)
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            Controls.Label {
                                visible: root.controller.defaultProfileName.length > 0
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("Default: %1", root.controller.defaultProfileName)
                                textFormat: Text.PlainText
                            }
                        }

                        Controls.Label {
                            visible: root.controller.profileCount === 0
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("No custom Konsole profiles found yet. Click \"New Profile\" to create one.")
                        }

                        Repeater {
                            model: root.controller.profiles

                            delegate: Rectangle {
                                id: pCard
                                required property var modelData

                                Layout.fillWidth: true
                                implicitHeight: Math.max(66, pRow.implicitHeight + 18)
                                radius: 8
                                color: Kirigami.Theme.backgroundColor
                                border.width: modelData.isDefault ? 2 : 1
                                border.color: modelData.isDefault
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.12)

                                RowLayout {
                                    id: pRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 10
                                    anchors.topMargin: 8
                                    anchors.bottomMargin: 8
                                    spacing: 10

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 3

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Controls.Label {
                                                text: pCard.modelData.name
                                                textFormat: Text.PlainText
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }

                                            Rectangle {
                                                visible: !!pCard.modelData.isDefault
                                                radius: 10
                                                implicitHeight: 20
                                                implicitWidth: defLbl.implicitWidth + 12
                                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                               Kirigami.Theme.highlightColor.g,
                                                               Kirigami.Theme.highlightColor.b, 0.18)
                                                Controls.Label {
                                                    id: defLbl
                                                    anchors.centerIn: parent
                                                    text: i18n("Default")
                                                    font.pixelSize: 11
                                                    font.weight: Font.DemiBold
                                                    color: Kirigami.Theme.highlightColor
                                                }
                                            }

                                            Rectangle {
                                                radius: 4
                                                implicitHeight: 20
                                                implicitWidth: csLbl.implicitWidth + 10
                                                color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                               Kirigami.Theme.textColor.g,
                                                               Kirigami.Theme.textColor.b, 0.08)
                                                Controls.Label {
                                                    id: csLbl
                                                    anchors.centerIn: parent
                                                    text: pCard.modelData.colorScheme
                                                    font.pixelSize: 11
                                                    color: Kirigami.Theme.disabledTextColor
                                                }
                                            }

                                            Rectangle {
                                                radius: 4
                                                implicitHeight: 20
                                                implicitWidth: ownLbl.implicitWidth + 10
                                                color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                               Kirigami.Theme.textColor.g,
                                                               Kirigami.Theme.textColor.b, 0.06)
                                                Controls.Label {
                                                    id: ownLbl
                                                    anchors.centerIn: parent
                                                    text: pCard.modelData.isUserOwned ? i18n("User") : i18n("System")
                                                    font.pixelSize: 11
                                                    color: Kirigami.Theme.disabledTextColor
                                                }
                                            }

                                            Item { Layout.fillWidth: true }
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            elide: Text.ElideRight
                                            text: {
                                                var base = i18n("%1 %2 pt · Cursor: %3 · %4",
                                                                pCard.modelData.fontFamily,
                                                                pCard.modelData.fontSize,
                                                                pCard.modelData.cursorShapeLabel,
                                                                pCard.modelData.historyLabel)
                                                if (pCard.modelData.command && pCard.modelData.command.length > 0) {
                                                    return base + " · " + pCard.modelData.command
                                                }
                                                return base
                                            }
                                            textFormat: Text.PlainText
                                        }
                                    }

                                    Controls.Button {
                                        text: i18n("Launch")
                                        icon.name: "utilities-terminal"
                                        onClicked: root.controller.launchProfile(pCard.modelData.name)
                                    }

                                    Controls.Button {
                                        visible: !pCard.modelData.isDefault
                                        text: i18n("Set Default")
                                        onClicked: root.controller.setDefaultProfile(pCard.modelData.fileName)
                                    }

                                    Controls.Button {
                                        text: i18n("Edit")
                                        icon.name: "document-edit"
                                        onClicked: editDialog.openForProfile(pCard.modelData)
                                    }

                                    Controls.ToolButton {
                                        id: pMoreBtn
                                        icon.name: "overflow-menu"
                                        onClicked: pMoreMenu.popup(pMoreBtn, 0, pMoreBtn.height)

                                        Controls.Menu {
                                            id: pMoreMenu
                                            Controls.MenuItem {
                                                text: i18n("Duplicate profile")
                                                icon.name: "edit-copy"
                                                onTriggered: root.controller.duplicateProfile(pCard.modelData.fileName)
                                            }
                                            Controls.MenuItem {
                                                text: i18n("Delete profile")
                                                icon.name: "edit-delete"
                                                enabled: !!pCard.modelData.isUserOwned
                                                onTriggered: root.controller.deleteProfile(pCard.modelData.fileName)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // 2) Shell Keybind & Readline QoL Helpers Card
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.bottomMargin: 16
                    implicitHeight: kbCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: kbCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "input-keyboard-symbolic"
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Controls.Label {
                                    text: i18n("Shell Keybind & Readline Helpers (%1 / 8 active)",
                                               root.controller.activeKeybindCount)
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    text: i18n("Written safely inside fenced PlasmaQoL markers in ~/.inputrc & ~/.bashrc without modifying your own lines")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            Controls.Button {
                                text: i18n("Enable Recommended")
                                icon.name: "dialog-ok-apply"
                                onClicked: root.controller.applyRecommendedKeybinds()
                            }

                            Controls.Button {
                                text: i18n("Clear Managed")
                                icon.name: "edit-clear"
                                enabled: root.controller.activeKeybindCount > 0
                                onClicked: root.controller.clearAllManagedKeybinds()
                            }
                        }

                        // Reusable toggle list
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: [
                                    {
                                        key: "historyPrefixSearch",
                                        badge: "↑ / ↓",
                                        title: i18n("Prefix-filtered command history"),
                                        desc: i18n("Type the start of a command (e.g. \"git \") then press Up/Down to cycle only matching commands."),
                                        checked: root.controller.historyPrefixSearch
                                    },
                                    {
                                        key: "caseInsensitiveCompletion",
                                        badge: "Tab",
                                        title: i18n("Case-insensitive Tab completion"),
                                        desc: i18n("Match files and folders regardless of capitalization (\"cd doc\" matches \"Documents/\")."),
                                        checked: root.controller.caseInsensitiveCompletion
                                    },
                                    {
                                        key: "singleTabCompletion",
                                        badge: "1× Tab",
                                        title: i18n("List matches on first Tab press"),
                                        desc: i18n("Immediately show ambiguous completion candidates instead of requiring two Tab presses."),
                                        checked: root.controller.singleTabCompletion
                                    },
                                    {
                                        key: "coloredCompletion",
                                        badge: "LS_COLORS",
                                        title: i18n("Colored Tab completions & file indicators"),
                                        desc: i18n("Highlight completion matches and show directory/executable indicators like ls --color."),
                                        checked: root.controller.coloredCompletion
                                    },
                                    {
                                        key: "ctrlArrowWordJump",
                                        badge: "Ctrl+← / →",
                                        title: i18n("Ctrl+Left / Ctrl+Right word jumping"),
                                        desc: i18n("Jump across whole words cleanly in Readline shells, Python REPL, and SSH sessions."),
                                        checked: root.controller.ctrlArrowWordJump
                                    },
                                    {
                                        key: "ctrlBackspaceKillWord",
                                        badge: "Ctrl+⌫",
                                        title: i18n("Ctrl+Backspace deletes previous word"),
                                        desc: i18n("Modern editor-style backward word deletion at the shell prompt."),
                                        checked: root.controller.ctrlBackspaceKillWord
                                    },
                                    {
                                        key: "disableBell",
                                        badge: "Mute",
                                        title: i18n("Silence terminal bell"),
                                        desc: i18n("Sets bell-style none in ~/.inputrc to stop completion beeps and flashes."),
                                        checked: root.controller.disableBell
                                    },
                                    {
                                        key: "enhancedBashHistory",
                                        badge: "~/.bashrc",
                                        title: i18n("Enhanced Bash history (50k deduplicated)"),
                                        desc: i18n("Keeps 50,000 deduplicated entries and appends history across concurrent terminal tabs."),
                                        checked: root.controller.enhancedBashHistory
                                    }
                                ]

                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: Math.max(54, helperRow.implicitHeight + 14)
                                    radius: 8
                                    color: Kirigami.Theme.backgroundColor
                                    border.width: 1
                                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                          Kirigami.Theme.textColor.g,
                                                          Kirigami.Theme.textColor.b, 0.1)

                                    RowLayout {
                                        id: helperRow
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        anchors.topMargin: 6
                                        anchors.bottomMargin: 6
                                        spacing: 10

                                        Rectangle {
                                            Layout.preferredWidth: 84
                                            implicitHeight: 24
                                            radius: 5
                                            color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                           Kirigami.Theme.highlightColor.g,
                                                           Kirigami.Theme.highlightColor.b, 0.14)
                                            Controls.Label {
                                                anchors.centerIn: parent
                                                text: modelData.badge
                                                font.family: "monospace"
                                                font.pixelSize: 11
                                                font.weight: Font.DemiBold
                                                color: Kirigami.Theme.highlightColor
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            Controls.Label {
                                                text: modelData.title
                                                textFormat: Text.PlainText
                                                font.weight: Font.Medium
                                            }
                                            Controls.Label {
                                                text: modelData.desc
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }

                                        Controls.Switch {
                                            checked: !!modelData.checked
                                            onToggled: root.controller[modelData.key] = checked
                                        }
                                    }
                                }
                            }
                        }

                        // Expandable live snippet preview
                        Controls.Button {
                            flat: true
                            icon.name: root.showSnippetPreview ? "arrow-up" : "arrow-down"
                            text: root.showSnippetPreview ? i18n("Hide managed snippet preview")
                                                          : i18n("Preview managed ~/.inputrc & ~/.bashrc snippets")
                            onClicked: root.showSnippetPreview = !root.showSnippetPreview
                        }

                        Rectangle {
                            visible: root.showSnippetPreview
                            Layout.fillWidth: true
                            implicitHeight: prevCol.implicitHeight + 16
                            radius: 6
                            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.12)
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: prevCol
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 6

                                Controls.Label {
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                    text: root.controller.inputRcPreview.length > 0
                                        ? "# ~/.inputrc\n" + root.controller.inputRcPreview
                                        : i18n("# ~/.inputrc — no managed directives enabled")
                                    textFormat: Text.PlainText
                                    wrapMode: Text.WrapAnywhere
                                    Layout.fillWidth: true
                                }

                                Controls.Label {
                                    visible: root.controller.bashRcPreview.length > 0
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                    text: "# ~/.bashrc\n" + root.controller.bashRcPreview
                                    textFormat: Text.PlainText
                                    wrapMode: Text.WrapAnywhere
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }
            }
        }

        // Bottom status strip
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 32
            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.08)

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.1)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 26
                anchors.rightMargin: 26
                spacing: 18

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("%1 Konsole profiles · %2 active shell helpers",
                               root.controller.profileCount,
                               root.controller.activeKeybindCount)
                }

                Item { Layout.fillWidth: true }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Konsole profiles in ~/.local/share/konsole · fenced snippets in ~/.inputrc & ~/.bashrc")
                }
            }
        }
    }
}
