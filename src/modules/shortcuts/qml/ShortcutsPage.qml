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
    property bool exportCustomOnly: false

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

    FileDialog {
        id: exportDialog
        title: i18n("Export KDE Global Shortcuts")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [i18n("PlasmaQoL shortcut profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.exportShortcutsToFile(selectedFile.toString(), root.exportCustomOnly)
            if (res.ok) {
                root.bannerMessage = i18np("Exported 1 shortcut binding to %2.",
                                           "Exported %1 shortcut bindings to %2.",
                                           res.count, res.path)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Export failed.")
                root.bannerIsError = true
            }
        }
    }

    FileDialog {
        id: importDialog
        title: i18n("Import KDE Global Shortcuts")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL shortcut profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.importShortcutsFromFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18np("Imported 1 updated shortcut binding (%2 unchanged/unknown skipped).",
                                           "Imported %1 updated shortcut bindings (%2 unchanged/unknown skipped).",
                                           res.applied, res.skipped)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Import failed.")
                root.bannerIsError = true
            }
        }
    }

    KeyCaptureDialog {
        id: captureDialog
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
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Shortcut Manager")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("Search global KDE Plasma shortcuts, spot conflicts, and back up your bindings")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.ToolButton {
                id: ioMenuBtn
                icon.name: "document-export"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Export or import shortcut profiles")
                onClicked: ioMenu.popup(ioMenuBtn, 0, ioMenuBtn.height)

                Controls.Menu {
                    id: ioMenu
                    Controls.MenuItem {
                        text: i18n("Export customized shortcuts to JSON…")
                        icon.name: "document-export"
                        onTriggered: {
                            root.exportCustomOnly = true
                            exportDialog.open()
                        }
                    }
                    Controls.MenuItem {
                        text: i18n("Export all shortcuts to JSON…")
                        icon.name: "document-export"
                        onTriggered: {
                            root.exportCustomOnly = false
                            exportDialog.open()
                        }
                    }
                    Controls.MenuSeparator {}
                    Controls.MenuItem {
                        text: i18n("Import shortcuts from JSON…")
                        icon.name: "document-import"
                        onTriggered: importDialog.open()
                    }
                }
            }

            Controls.ToolButton {
                icon.name: "view-refresh"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Reload ~/.config/kglobalshortcutsrc (Ctrl+R)")
                onClicked: root.controller.refresh()
            }
        }

        // Filter chips + search + component picker
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 12
            spacing: 8

            Repeater {
                model: [
                    { id: "assigned", label: i18n("Assigned"), count: root.controller.assignedCount },
                    { id: "customized", label: i18n("Customized"), count: root.controller.customCount },
                    { id: "conflicts", label: i18n("Conflicts"), count: root.controller.conflictCount },
                    { id: "all", label: i18n("All"), count: root.controller.totalCount }
                ]

                delegate: Controls.AbstractButton {
                    id: chip
                    required property var modelData
                    readonly property bool selected: root.controller.filterMode === modelData.id

                    implicitHeight: 30
                    leftPadding: 12
                    rightPadding: 12
                    onClicked: root.controller.filterMode = modelData.id

                    background: Rectangle {
                        radius: 15
                        color: chip.selected
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.18)
                            : (chip.hovered
                                ? Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.08)
                                : "transparent")
                        border.width: 1
                        border.color: chip.selected
                            ? Kirigami.Theme.highlightColor
                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.16)
                    }

                    contentItem: RowLayout {
                        spacing: 6

                        Controls.Label {
                            text: chip.modelData.label
                            font.pixelSize: 12
                            font.weight: chip.selected ? Font.DemiBold : Font.Normal
                            color: chip.selected ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        }

                        Controls.Label {
                            text: String(chip.modelData.count)
                            font.pixelSize: 12
                            font.weight: chip.selected ? Font.DemiBold : Font.Normal
                            color: (chip.modelData.id === "conflicts" && chip.modelData.count > 0)
                                ? Kirigami.Theme.neutralTextColor
                                : (chip.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor)
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            Controls.ComboBox {
                id: compCombo
                Layout.preferredWidth: 210
                model: root.controller.components
                textRole: "name"
                valueRole: "id"
                onActivated: function(idx) {
                    var item = root.controller.components[idx]
                    if (item) {
                        root.controller.componentFilter = item.id
                    }
                }
            }

            Kirigami.SearchField {
                Layout.preferredWidth: 230
                placeholderText: i18n("Search action or key (e.g. Meta+D)")
                text: root.controller.searchQuery
                onTextChanged: root.controller.searchQuery = text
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

        // Virtualized list of shortcuts
        ListView {
            id: listView
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            clip: true
            spacing: 8
            model: root.controller.model
            Controls.ScrollBar.vertical: Controls.ScrollBar {}

            delegate: Rectangle {
                required property string componentId
                required property string componentName
                required property string actionId
                required property string actionName
                required property var activeKeys
                required property string activeKeysLabel
                required property string defaultKeysLabel
                required property bool isAssigned
                required property bool isCustom
                required property bool hasConflict
                required property string conflictSummary

                width: listView.width - 10
                implicitHeight: Math.max(62, rowLayout.implicitHeight + 22)
                radius: 8
                color: Kirigami.Theme.alternateBackgroundColor
                border.width: 1
                border.color: hasConflict
                    ? Qt.rgba(Kirigami.Theme.neutralTextColor.r,
                              Kirigami.Theme.neutralTextColor.g,
                              Kirigami.Theme.neutralTextColor.b, 0.55)
                    : Qt.rgba(Kirigami.Theme.textColor.r,
                              Kirigami.Theme.textColor.g,
                              Kirigami.Theme.textColor.b, 0.12)

                RowLayout {
                    id: rowLayout
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 12
                    anchors.topMargin: 10
                    anchors.bottomMargin: 10
                    spacing: 12

                    // Action name + component + optional conflict warning
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Controls.Label {
                                text: actionName
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.maximumWidth: 340
                            }

                            Rectangle {
                                radius: 4
                                implicitHeight: 20
                                implicitWidth: compLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.textColor.r,
                                               Kirigami.Theme.textColor.g,
                                               Kirigami.Theme.textColor.b, 0.08)
                                Controls.Label {
                                    id: compLbl
                                    anchors.centerIn: parent
                                    text: componentName
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }

                            Rectangle {
                                visible: isCustom
                                radius: 10
                                implicitHeight: 20
                                implicitWidth: custLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                               Kirigami.Theme.highlightColor.g,
                                               Kirigami.Theme.highlightColor.b, 0.16)
                                Controls.Label {
                                    id: custLbl
                                    anchors.centerIn: parent
                                    text: i18n("Custom")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: Kirigami.Theme.highlightColor
                                }
                            }

                            Rectangle {
                                visible: hasConflict
                                radius: 10
                                implicitHeight: 20
                                implicitWidth: confLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.neutralTextColor.r,
                                               Kirigami.Theme.neutralTextColor.g,
                                               Kirigami.Theme.neutralTextColor.b, 0.2)
                                Controls.Label {
                                    id: confLbl
                                    anchors.centerIn: parent
                                    text: i18n("Conflict")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: Kirigami.Theme.neutralTextColor
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }

                        Controls.Label {
                            visible: hasConflict && conflictSummary.length > 0
                            Layout.fillWidth: true
                            font.pixelSize: 12
                            color: Kirigami.Theme.neutralTextColor
                            elide: Text.ElideRight
                            text: i18n("Also bound to: %1", conflictSummary)
                        }
                    }

                    // Keycap pills
                    Flow {
                        Layout.preferredWidth: 220
                        Layout.minimumWidth: 220
                        Layout.maximumWidth: 220
                        spacing: 6

                        Repeater {
                            model: activeKeys.length > 0 ? activeKeys : [i18n("Unassigned")]

                            delegate: Rectangle {
                                required property string modelData
                                readonly property bool emptyKey: activeKeys.length === 0
                                radius: 5
                                implicitHeight: 24
                                implicitWidth: keyLbl.implicitWidth + 14
                                color: emptyKey
                                    ? "transparent"
                                    : Qt.darker(Kirigami.Theme.backgroundColor, 1.15)
                                border.width: 1
                                border.color: emptyKey
                                    ? Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.12)
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.24)

                                Controls.Label {
                                    id: keyLbl
                                    anchors.centerIn: parent
                                    text: modelData
                                    font.family: emptyKey ? "" : "monospace"
                                    font.pixelSize: 11
                                    font.weight: emptyKey ? Font.Normal : Font.DemiBold
                                    color: emptyKey ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
                                }
                            }
                        }
                    }

                    // Quick actions
                    RowLayout {
                        Layout.preferredWidth: 112
                        spacing: 4

                        Item { Layout.fillWidth: true }

                        Controls.Button {
                            text: i18n("Edit")
                            icon.name: "document-edit"
                            onClicked: captureDialog.openForAction(
                                componentId, componentName, actionId, actionName, activeKeys, defaultKeysLabel)
                        }

                        Controls.ToolButton {
                            visible: isCustom
                            icon.name: "edit-undo"
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: i18n("Reset to default (%1)", defaultKeysLabel)
                            onClicked: root.controller.resetShortcutToDefault(componentId, actionId)
                        }
                    }
                }
            }

            Controls.Label {
                anchors.centerIn: parent
                visible: listView.count === 0
                color: Kirigami.Theme.disabledTextColor
                text: root.controller.filterMode === "conflicts"
                    ? i18n("No shortcut conflicts detected — everything is clean.")
                    : i18n("No shortcuts match your current filter.")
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
                    text: i18n("%1 assigned · %2 customized · %3 conflicts",
                               root.controller.assignedCount,
                               root.controller.customCount,
                               root.controller.conflictCount)
                }

                Item { Layout.fillWidth: true }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Source: ~/.config/kglobalshortcutsrc · org.kde.KGlobalAccel")
                }
            }
        }
    }
}
