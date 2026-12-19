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
    property bool applyTilingToCurrentOnly: false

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
        title: i18n("Export Desktop Grid Profiles")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [i18n("PlasmaQoL Desktop Grid profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.exportProfilesToFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18n("Exported %1 Desktop Grid profiles to %2.", res.count, res.path)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Export failed.")
                root.bannerIsError = true
            }
        }
    }

    FileDialog {
        id: importDialog
        title: i18n("Import Desktop Grid Profiles")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL Desktop Grid profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.importProfilesFromFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18np("Imported 1 Desktop Grid profile.",
                                           "Imported %1 Desktop Grid profiles.",
                                           res.imported)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Import failed.")
                root.bannerIsError = true
            }
        }
    }

    // Rename desktop dialog
    Controls.Dialog {
        id: renameDialog
        property string targetId: ""
        property string targetName: ""

        title: i18n("Rename Virtual Desktop")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 420, 420)
        standardButtons: Controls.Dialog.NoButton

        function openFor(id, currentName) {
            targetId = id
            targetName = currentName || ""
            open()
            renameField.forceActiveFocus()
            renameField.selectAll()
        }

        contentItem: ColumnLayout {
            spacing: 12
            Controls.TextField {
                id: renameField
                Layout.fillWidth: true
                text: renameDialog.targetName
                placeholderText: i18n("Desktop name")
                onTextEdited: renameDialog.targetName = text
                onAccepted: {
                    if (renameDialog.targetName.trim().length > 0) {
                        root.controller.renameDesktop(renameDialog.targetId, renameDialog.targetName)
                        renameDialog.close()
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Controls.Button {
                    text: i18n("Cancel")
                    onClicked: renameDialog.close()
                }
                Controls.Button {
                    text: i18n("Save")
                    icon.name: "document-save"
                    enabled: renameDialog.targetName.trim().length > 0
                    onClicked: {
                        root.controller.renameDesktop(renameDialog.targetId, renameDialog.targetName)
                        renameDialog.close()
                    }
                }
            }
        }
    }

    // Save current setup as profile dialog
    Controls.Dialog {
        id: saveProfileDialog
        property string profileName: ""

        title: i18n("Save Desktop Grid Profile")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 440, 440)
        standardButtons: Controls.Dialog.NoButton

        function openPrompt() {
            profileName = ""
            open()
            profileNameField.forceActiveFocus()
        }

        contentItem: ColumnLayout {
            spacing: 12
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
                text: i18n("Saves your current %1×%2 grid (%3 desktops), desktop names, wrap-around preference, and Plasma Quick Tiling layout.",
                           root.controller.rows, root.controller.columns, root.controller.desktopCount)
            }
            Controls.TextField {
                id: profileNameField
                Layout.fillWidth: true
                text: saveProfileDialog.profileName
                placeholderText: i18n("e.g. Ultrawide Coding, Work 2×2, Gaming")
                onTextEdited: saveProfileDialog.profileName = text
                onAccepted: {
                    if (saveProfileDialog.profileName.trim().length > 0) {
                        root.controller.saveCurrentAsProfile(saveProfileDialog.profileName)
                        saveProfileDialog.close()
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Controls.Button {
                    text: i18n("Cancel")
                    onClicked: saveProfileDialog.close()
                }
                Controls.Button {
                    text: i18n("Save Profile")
                    icon.name: "document-save"
                    enabled: saveProfileDialog.profileName.trim().length > 0
                    onClicked: {
                        root.controller.saveCurrentAsProfile(saveProfileDialog.profileName)
                        saveProfileDialog.close()
                    }
                }
            }
        }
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
                    text: i18n("Desktop Grid Hub")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("Arrange virtual desktop grids, Plasma Quick Tiling zones, and saveable workspace profiles")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.Button {
                text: i18n("Add Desktop")
                icon.name: "list-add"
                highlighted: true
                onClicked: root.controller.addDesktop()
            }

            Controls.Button {
                text: i18n("Save Profile")
                icon.name: "document-save"
                onClicked: saveProfileDialog.openPrompt()
            }

            Controls.ToolButton {
                id: ioBtn
                icon.name: "document-export"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Export or import Desktop Grid profiles")
                onClicked: ioMenu.popup(ioBtn, 0, ioBtn.height)

                Controls.Menu {
                    id: ioMenu
                    Controls.MenuItem {
                        text: i18n("Export profiles to JSON…")
                        icon.name: "document-export"
                        onTriggered: exportDialog.open()
                    }
                    Controls.MenuItem {
                        text: i18n("Import profiles from JSON…")
                        icon.name: "document-import"
                        onTriggered: importDialog.open()
                    }
                }
            }

            Controls.ToolButton {
                icon.name: "view-refresh"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Refresh virtual desktop state (Ctrl+R)")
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

        // Scrollable workspace content
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 14

                // 1) Virtual Desktop Grid section
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: gridSectionCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: gridSectionCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 12

                        // Grid toolbar: quick presets, rows stepper, wrap-around
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "view-grid-symbolic"
                            }

                            Controls.Label {
                                text: i18n("Virtual Desktops (%1×%2)", root.controller.rows, root.controller.columns)
                                font.weight: Font.DemiBold
                            }

                            Repeater {
                                model: [
                                    { label: "1×4", r: 1, c: 4 },
                                    { label: "2×2", r: 2, c: 2 },
                                    { label: "2×3", r: 2, c: 3 },
                                    { label: "3×3", r: 3, c: 3 }
                                ]
                                delegate: Controls.Button {
                                    required property var modelData
                                    text: modelData.label
                                    flat: true
                                    onClicked: root.controller.applyGridDimensions(modelData.r, modelData.c)
                                }
                            }

                            Item { Layout.fillWidth: true }

                            Controls.Label {
                                text: i18n("Rows:")
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                            }

                            Controls.SpinBox {
                                from: 1
                                to: Math.min(6, Math.max(1, root.controller.desktopCount))
                                value: root.controller.rows
                                onValueModified: root.controller.setRows(value)
                            }

                            Controls.CheckBox {
                                text: i18n("Wrap edges")
                                checked: root.controller.wrapAround
                                onToggled: root.controller.setWrapAround(checked)
                            }
                        }

                        // Visual interactive desktop grid
                        GridLayout {
                            Layout.fillWidth: true
                            columns: Math.max(1, Math.min(4, root.controller.columns))
                            columnSpacing: 10
                            rowSpacing: 10

                            Repeater {
                                model: root.controller.desktops

                                delegate: Rectangle {
                                    id: deskCard
                                    required property var modelData
                                    readonly property bool active: !!modelData.isCurrent

                                    Layout.fillWidth: true
                                    implicitHeight: 92
                                    radius: 8
                                    color: deskCard.active
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.14)
                                        : Kirigami.Theme.backgroundColor
                                    border.width: deskCard.active ? 2 : 1
                                    border.color: deskCard.active
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Rectangle {
                                                radius: 4
                                                implicitWidth: 22
                                                implicitHeight: 20
                                                color: deskCard.active
                                                    ? Kirigami.Theme.highlightColor
                                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                                              Kirigami.Theme.textColor.g,
                                                              Kirigami.Theme.textColor.b, 0.12)
                                                Controls.Label {
                                                    anchors.centerIn: parent
                                                    text: String(deskCard.modelData.number)
                                                    font.pixelSize: 11
                                                    font.weight: Font.Bold
                                                    color: deskCard.active ? Kirigami.Theme.highlightedTextColor
                                                                           : Kirigami.Theme.textColor
                                                }
                                            }

                                            Controls.Label {
                                                text: deskCard.modelData.name
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }

                                            Rectangle {
                                                visible: deskCard.active
                                                radius: 8
                                                implicitHeight: 18
                                                implicitWidth: curLbl.implicitWidth + 10
                                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                               Kirigami.Theme.highlightColor.g,
                                                               Kirigami.Theme.highlightColor.b, 0.22)
                                                Controls.Label {
                                                    id: curLbl
                                                    anchors.centerIn: parent
                                                    text: i18n("Current")
                                                    font.pixelSize: 10
                                                    font.weight: Font.DemiBold
                                                    color: Kirigami.Theme.highlightColor
                                                }
                                            }
                                        }

                                        Item { Layout.fillHeight: true }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 4

                                            Controls.Button {
                                                text: deskCard.active ? i18n("Active") : i18n("Switch")
                                                enabled: !deskCard.active
                                                flat: true
                                                onClicked: root.controller.switchToDesktop(deskCard.modelData.id)
                                            }

                                            Item { Layout.fillWidth: true }

                                            Controls.ToolButton {
                                                icon.name: "document-edit"
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: i18n("Rename desktop")
                                                onClicked: renameDialog.openFor(deskCard.modelData.id,
                                                                                deskCard.modelData.name)
                                            }

                                            Controls.ToolButton {
                                                icon.name: "edit-delete"
                                                enabled: root.controller.desktopCount > 1
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: i18n("Remove desktop")
                                                onClicked: root.controller.removeDesktop(deskCard.modelData.id)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // 2) Plasma 6 Quick Tiling / Window Snap Layouts section
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: tilingCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: tilingCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "view-split-left-right"
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Controls.Label {
                                    text: i18n("Plasma Quick Tiling Snap Zones")
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    text: i18n("Hold Shift while dragging windows to snap into these zones (or press Meta+T to fine-tune)")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            Controls.CheckBox {
                                text: i18n("Current desktop only")
                                checked: root.applyTilingToCurrentOnly
                                onToggled: root.applyTilingToCurrentOnly = checked
                            }

                            Controls.Label {
                                text: i18n("Gap:")
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                            }

                            Controls.SpinBox {
                                from: 0
                                to: 24
                                value: root.controller.tilePadding
                                textFromValue: function(val) { return val + " px" }
                                onValueModified: root.controller.setTilePadding(value)
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 3
                            columnSpacing: 10
                            rowSpacing: 10

                            Repeater {
                                model: root.controller.tilingPresets

                                delegate: Controls.AbstractButton {
                                    id: tileBtn
                                    required property var modelData
                                    readonly property bool selected: root.controller.activeTilingPresetId === modelData.id

                                    Layout.fillWidth: true
                                    implicitHeight: 98
                                    onClicked: root.controller.applyTilingPreset(
                                        modelData.id,
                                        root.applyTilingToCurrentOnly ? root.controller.currentDesktopId : "")

                                    background: Rectangle {
                                        radius: 8
                                        color: tileBtn.selected
                                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                      Kirigami.Theme.highlightColor.g,
                                                      Kirigami.Theme.highlightColor.b, 0.14)
                                            : (tileBtn.hovered
                                                ? Qt.rgba(Kirigami.Theme.textColor.r,
                                                          Kirigami.Theme.textColor.g,
                                                          Kirigami.Theme.textColor.b, 0.06)
                                                : Kirigami.Theme.backgroundColor)
                                        border.width: tileBtn.selected ? 2 : 1
                                        border.color: tileBtn.selected
                                            ? Kirigami.Theme.highlightColor
                                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.14)
                                    }

                                    contentItem: RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 10

                                        // Miniature layout preview
                                        Item {
                                            Layout.preferredWidth: 64
                                            Layout.preferredHeight: 42
                                            readonly property color paneFill: tileBtn.selected
                                                ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                          Kirigami.Theme.highlightColor.g,
                                                          Kirigami.Theme.highlightColor.b, 0.35)
                                                : Qt.rgba(Kirigami.Theme.textColor.r,
                                                          Kirigami.Theme.textColor.g,
                                                          Kirigami.Theme.textColor.b, 0.16)

                                            RowLayout {
                                                anchors.fill: parent
                                                spacing: 3
                                                visible: tileBtn.modelData.id === "split-50-50"
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                spacing: 3
                                                visible: tileBtn.modelData.id === "ultrawide-focus"
                                                Rectangle { Layout.preferredWidth: 14; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.preferredWidth: 14; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                spacing: 3
                                                visible: tileBtn.modelData.id === "main-and-stack"
                                                Rectangle { Layout.preferredWidth: 38; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    Layout.fillHeight: true
                                                    spacing: 3
                                                    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.parent.paneFill }
                                                    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.parent.paneFill }
                                                }
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                spacing: 3
                                                visible: tileBtn.modelData.id === "three-columns"
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                            }

                                            GridLayout {
                                                anchors.fill: parent
                                                columns: 2
                                                columnSpacing: 3
                                                rowSpacing: 3
                                                visible: tileBtn.modelData.id === "quad-2x2"
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                spacing: 3
                                                visible: tileBtn.modelData.id === "wide-70-30"
                                                Rectangle { Layout.preferredWidth: 42; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 3; color: parent.parent.paneFill }
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2

                                            Controls.Label {
                                                text: tileBtn.modelData.name
                                                font.weight: Font.DemiBold
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }

                                            Controls.Label {
                                                text: tileBtn.modelData.subtitle
                                                font.pixelSize: 11
                                                color: Kirigami.Theme.disabledTextColor
                                                wrapMode: Text.WordWrap
                                                maximumLineCount: 2
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // 3) Saved Workspace Profiles section
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.bottomMargin: 16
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
                                source: "bookmarks"
                            }

                            Controls.Label {
                                text: i18n("Saved Workspace Profiles (%1)", root.controller.profileCount)
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            Controls.Button {
                                text: i18n("Save Current Setup")
                                icon.name: "document-save"
                                flat: true
                                onClicked: saveProfileDialog.openPrompt()
                            }
                        }

                        Controls.Label {
                            visible: root.controller.profileCount === 0
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("No saved profiles yet. Save your current desktop layout and tiling zones to switch between setups in one click.")
                        }

                        Repeater {
                            model: root.controller.profiles

                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 54
                                radius: 8
                                color: Kirigami.Theme.backgroundColor
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.12)

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 10
                                    spacing: 10

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Controls.Label {
                                            text: modelData.name
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Controls.Label {
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                            text: i18n("%1×%2 grid (%3 desktops) · Tiling: %4 · Gap %5 px",
                                                       modelData.rows,
                                                       modelData.columns,
                                                       modelData.desktopCount,
                                                       modelData.tilingPresetId,
                                                       modelData.tilePadding)
                                        }
                                    }

                                    Controls.Button {
                                        text: i18n("Apply")
                                        icon.name: "dialog-ok-apply"
                                        onClicked: root.controller.applyProfile(modelData.id)
                                    }

                                    Controls.ToolButton {
                                        icon.name: "edit-delete"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Delete profile")
                                        onClicked: root.controller.deleteProfile(modelData.id)
                                    }
                                }
                            }
                        }
                    }
                }

                // ===== SECTION 4: EASY WINDOW RESIZE (CUSTOM SIZE-TO-HOTKEY PRESETS) =====
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: resizeCol.implicitHeight + 32
                    radius: 8
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: resizeCol
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Controls.Label {
                                    text: i18n("Easy Window Resize (Size-to-Hotkey Presets)")
                                    font.weight: Font.DemiBold
                                }

                                Controls.Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                    text: i18n("Configure custom window dimensions (px or %) and bind each size to a global KWin 6 hotkey so pressing a shortcut instantly resizes and aligns the active window.")
                                }
                            }

                            Controls.Button {
                                text: i18n("Add Size Preset")
                                icon.name: "list-add"
                                onClicked: {
                                    resizePresetDialog.presetId = ""
                                    resizePresetDialog.presetName = ""
                                    resizePresetDialog.widthVal = 1280
                                    resizePresetDialog.heightVal = 720
                                    resizePresetDialog.isPercentage = false
                                    resizePresetDialog.positionVal = "center"
                                    resizePresetDialog.shortcutVal = "Meta+Alt+6"
                                    resizePresetDialog.open()
                                }
                            }

                            Controls.Button {
                                text: i18n("Apply to KWin")
                                icon.name: "dialog-ok-apply"
                                onClicked: root.controller.applyResizePresetsToKWin()
                            }
                        }

                        Repeater {
                            model: root.controller.resizePresets
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: resizeRow.implicitHeight + 16
                                radius: 6
                                color: Kirigami.Theme.backgroundColor
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.1)

                                RowLayout {
                                    id: resizeRow
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 10

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Controls.Label {
                                            font.weight: Font.Medium
                                            text: modelData.name
                                        }

                                        Controls.Label {
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            text: i18n("%1 · Align: %2", modelData.dimensionLabel, modelData.position)
                                        }
                                    }

                                    Rectangle {
                                        visible: (modelData.shortcut || "").length > 0
                                        radius: 4
                                        implicitHeight: 22
                                        implicitWidth: keyLbl.implicitWidth + 12
                                        color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                       Kirigami.Theme.highlightColor.g,
                                                       Kirigami.Theme.highlightColor.b, 0.16)
                                        Controls.Label {
                                            id: keyLbl
                                            anchors.centerIn: parent
                                            font.family: "monospace"
                                            font.pixelSize: 11
                                            text: modelData.shortcut
                                        }
                                    }

                                    Controls.ToolButton {
                                        icon.name: "document-edit"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Edit size preset")
                                        onClicked: {
                                            resizePresetDialog.presetId = modelData.id
                                            resizePresetDialog.presetName = modelData.name
                                            resizePresetDialog.widthVal = modelData.width
                                            resizePresetDialog.heightVal = modelData.height
                                            resizePresetDialog.isPercentage = !!modelData.percentage
                                            resizePresetDialog.positionVal = modelData.position || "center"
                                            resizePresetDialog.shortcutVal = modelData.shortcut || ""
                                            resizePresetDialog.open()
                                        }
                                    }

                                    Controls.ToolButton {
                                        icon.name: "edit-delete"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Delete size preset")
                                        onClicked: root.controller.deleteResizePreset(modelData.id)
                                    }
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
                    text: i18n("%1 desktops · %2×%3 grid · %4 saved profiles",
                               root.controller.desktopCount,
                               root.controller.rows,
                               root.controller.columns,
                               root.controller.profileCount)
                }

                Item { Layout.fillWidth: true }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Live sync via org.kde.KWin /VirtualDesktopManager & ~/.config/kwinrc")
                }
            }
        }
    }

    Controls.Dialog {
        id: resizePresetDialog
        property string presetId: ""
        property string presetName: ""
        property int widthVal: 1280
        property int heightVal: 720
        property bool isPercentage: false
        property string positionVal: "center"
        property string shortcutVal: "Meta+Alt+1"

        readonly property var positionOptions: ["center", "left", "right", "top-left", "top-right", "keep"]

        title: presetId.length > 0 ? i18n("Edit Window Size Preset") : i18n("Add Window Size Preset")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: 440
        standardButtons: Controls.Dialog.Cancel | Controls.Dialog.Ok

        contentItem: ColumnLayout {
            spacing: 10

            Controls.Label { text: i18n("Preset name:"); font.weight: Font.Medium }
            Controls.TextField {
                Layout.fillWidth: true
                placeholderText: i18n("e.g. Coding 1440×900")
                text: resizePresetDialog.presetName
                onTextEdited: resizePresetDialog.presetName = text
            }

            Controls.CheckBox {
                text: i18n("Use percentage of monitor work area (%) instead of pixels")
                checked: resizePresetDialog.isPercentage
                onToggled: {
                    resizePresetDialog.isPercentage = checked
                    if (checked && resizePresetDialog.widthVal > 100) {
                        resizePresetDialog.widthVal = 60
                        resizePresetDialog.heightVal = 90
                    } else if (!checked && resizePresetDialog.widthVal <= 100) {
                        resizePresetDialog.widthVal = 1280
                        resizePresetDialog.heightVal = 720
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label { text: i18n("Width:") }
                Controls.SpinBox {
                    from: resizePresetDialog.isPercentage ? 10 : 200
                    to: resizePresetDialog.isPercentage ? 100 : 7680
                    stepSize: resizePresetDialog.isPercentage ? 5 : 40
                    editable: true
                    value: resizePresetDialog.widthVal
                    onValueModified: resizePresetDialog.widthVal = value
                }

                Controls.Label { text: i18n("Height:") }
                Controls.SpinBox {
                    from: resizePresetDialog.isPercentage ? 10 : 200
                    to: resizePresetDialog.isPercentage ? 100 : 4320
                    stepSize: resizePresetDialog.isPercentage ? 5 : 40
                    editable: true
                    value: resizePresetDialog.heightVal
                    onValueModified: resizePresetDialog.heightVal = value
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label { text: i18n("Alignment:") }
                Controls.ComboBox {
                    Layout.fillWidth: true
                    model: resizePresetDialog.positionOptions
                    currentIndex: Math.max(0, resizePresetDialog.positionOptions.indexOf(resizePresetDialog.positionVal))
                    onActivated: function(idx) { resizePresetDialog.positionVal = resizePresetDialog.positionOptions[idx] }
                }
            }

            Controls.Label { text: i18n("Global hotkey (KWin shortcut):"); font.weight: Font.Medium }
            Controls.TextField {
                Layout.fillWidth: true
                placeholderText: i18n("e.g. Meta+Alt+1 or Ctrl+Alt+R")
                text: resizePresetDialog.shortcutVal
                onTextEdited: resizePresetDialog.shortcutVal = text
            }
        }

        onAccepted: {
            root.controller.saveResizePreset({
                id: presetId,
                name: presetName,
                width: widthVal,
                height: heightVal,
                percentage: isPercentage,
                position: positionVal,
                shortcut: shortcutVal
            })
        }
    }
}
