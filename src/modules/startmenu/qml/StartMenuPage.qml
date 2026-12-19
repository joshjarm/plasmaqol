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
        title: i18n("Export Start Menu Customizations")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [i18n("PlasmaQoL Start Menu profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.exportOverridesToFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18n("Exported Start Menu overrides to %1.", res.path)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Export failed.")
                root.bannerIsError = true
            }
        }
    }

    FileDialog {
        id: importDialog
        title: i18n("Import Start Menu Customizations")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL Start Menu profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.importOverridesFromFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18np("Applied 1 Start Menu override (%2 uninstalled apps skipped).",
                                           "Applied %1 Start Menu overrides (%2 uninstalled apps skipped).",
                                           res.applied, res.skipped)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Import failed.")
                root.bannerIsError = true
            }
        }
    }

    EditDesktopEntryDialog {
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
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Start Menu Organizer")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("Rename, categorize, and hide application entries safely via ~/.local/share/applications")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.ToolButton {
                id: ioBtn
                icon.name: "document-export"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Export or import Start Menu customizations")
                onClicked: ioMenu.popup(ioBtn, 0, ioBtn.height)

                Controls.Menu {
                    id: ioMenu
                    Controls.MenuItem {
                        text: i18n("Export customizations to JSON…")
                        icon.name: "document-export"
                        onTriggered: exportDialog.open()
                    }
                    Controls.MenuItem {
                        text: i18n("Import customizations from JSON…")
                        icon.name: "document-import"
                        onTriggered: importDialog.open()
                    }
                }
            }

            Controls.ToolButton {
                icon.name: "view-refresh"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Rescan desktop entries (Ctrl+R)")
                onClicked: root.controller.refresh()
            }
        }

        // Filter chips + category picker + search
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 12
            spacing: 8

            Repeater {
                model: [
                    { id: "visible", label: i18n("Visible"), count: root.controller.visibleCount },
                    { id: "hidden", label: i18n("Hidden"), count: root.controller.hiddenCount },
                    { id: "customized", label: i18n("Customized"), count: root.controller.customizedCount },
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
                            color: chip.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            Controls.ComboBox {
                Layout.preferredWidth: 190
                model: root.controller.categoryChoices
                textRole: "name"
                valueRole: "id"
                onActivated: function(idx) {
                    var item = root.controller.categoryChoices[idx]
                    if (item) {
                        root.controller.categoryFilter = item.id
                    }
                }
            }

            Kirigami.SearchField {
                Layout.preferredWidth: 220
                placeholderText: i18n("Search apps or .desktop ID")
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

        // Virtualized list of applications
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
                required property string desktopId
                required property string name
                required property string comment
                required property string iconName
                required property var categories
                required property string primaryCategory
                required property bool hidden
                required property bool hasOverride
                required property bool isUserOnly
                required property string sourceKind

                width: listView.width - 10
                implicitHeight: Math.max(64, rowLayout.implicitHeight + 20)
                radius: 8
                color: Kirigami.Theme.alternateBackgroundColor
                opacity: hidden ? 0.72 : 1.0
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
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

                    Kirigami.Icon {
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        source: iconName
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Controls.Label {
                                text: name
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.maximumWidth: 280
                            }

                            Rectangle {
                                radius: 4
                                implicitHeight: 20
                                implicitWidth: catLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.textColor.r,
                                               Kirigami.Theme.textColor.g,
                                               Kirigami.Theme.textColor.b, 0.08)
                                Controls.Label {
                                    id: catLbl
                                    anchors.centerIn: parent
                                    text: primaryCategory
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }

                            Rectangle {
                                radius: 4
                                implicitHeight: 20
                                implicitWidth: srcLbl.implicitWidth + 10
                                color: Qt.rgba(Kirigami.Theme.textColor.r,
                                               Kirigami.Theme.textColor.g,
                                               Kirigami.Theme.textColor.b, 0.06)
                                Controls.Label {
                                    id: srcLbl
                                    anchors.centerIn: parent
                                    text: sourceKind
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }

                            Rectangle {
                                visible: hasOverride
                                radius: 10
                                implicitHeight: 20
                                implicitWidth: ovLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                               Kirigami.Theme.highlightColor.g,
                                               Kirigami.Theme.highlightColor.b, 0.16)
                                Controls.Label {
                                    id: ovLbl
                                    anchors.centerIn: parent
                                    text: i18n("Custom")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: Kirigami.Theme.highlightColor
                                }
                            }

                            Rectangle {
                                visible: hidden
                                radius: 10
                                implicitHeight: 20
                                implicitWidth: hidLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.neutralTextColor.r,
                                               Kirigami.Theme.neutralTextColor.g,
                                               Kirigami.Theme.neutralTextColor.b, 0.18)
                                Controls.Label {
                                    id: hidLbl
                                    anchors.centerIn: parent
                                    text: i18n("Hidden")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: Kirigami.Theme.neutralTextColor
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            elide: Text.ElideRight
                            text: comment.length > 0 ? comment : desktopId
                        }
                    }

                    RowLayout {
                        Layout.preferredWidth: 196
                        spacing: 6

                        Item { Layout.fillWidth: true }

                        Controls.Button {
                            text: hidden ? i18n("Unhide") : i18n("Hide")
                            icon.name: hidden ? "view-visible" : "view-hidden"
                            onClicked: root.controller.toggleHidden(desktopId)
                        }

                        Controls.Button {
                            text: i18n("Edit")
                            icon.name: "document-edit"
                            onClicked: editDialog.openForEntry(
                                desktopId, name, comment, iconName, categories, hidden, hasOverride, isUserOnly)
                        }

                        Controls.ToolButton {
                            visible: hasOverride && !isUserOnly
                            icon.name: "edit-undo"
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: i18n("Revert to system default")
                            onClicked: root.controller.revertOverride(desktopId)
                        }
                    }
                }
            }

            Controls.Label {
                anchors.centerIn: parent
                visible: listView.count === 0
                color: Kirigami.Theme.disabledTextColor
                text: i18n("No applications match your current filter.")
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
                    text: i18n("%1 visible · %2 hidden · %3 customized",
                               root.controller.visibleCount,
                               root.controller.hiddenCount,
                               root.controller.customizedCount)
                }

                Item { Layout.fillWidth: true }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Overrides saved in ~/.local/share/applications · auto-refreshes kbuildsycoca6")
                }
            }
        }
    }
}
