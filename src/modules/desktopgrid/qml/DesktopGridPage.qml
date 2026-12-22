// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    property var shortcutsController
    property string bannerMessage: ""
    property bool bannerIsError: false
    property var vdesktopHotkeys: []

    readonly property var vp: controller ? controller.viewportSettings : ({})

    function reloadVDesktopHotkeys() {
        if (!shortcutsController) {
            vdesktopHotkeys = []
            return
        }
        vdesktopHotkeys = shortcutsController.kwinActionsMatching([
            "Overview",
            "Grid View",
            "Switch One Desktop to the Left",
            "Switch One Desktop to the Right",
            "Switch One Desktop Up",
            "Switch One Desktop Down",
            "Switch to Desktop 1",
            "Switch to Desktop 2",
            "Switch to Desktop 3",
            "Switch to Desktop 4",
            "Switch to Desktop 5",
            "Switch to Desktop 6",
            "Window to Desktop 1",
            "Window to Desktop 2",
            "Window to Desktop 3",
            "Window to Desktop 4"
        ])
    }

    Component.onCompleted: reloadVDesktopHotkeys()

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
    }

    Connections {
        target: root.shortcutsController
        function onCountsChanged() {
            root.reloadVDesktopHotkeys()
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

                // 2) Overview, Virtual Desktop Bar & Switcher Viewport section
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: vpCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: vpCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "preferences-desktop-virtualdesktops"
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Controls.Label {
                                    text: i18n("Virtual Desktop Viewport & Overview Behavior")
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    text: i18n("Customize Overview layout, desktop switch animation, on-screen indicator, and Virtual Desktop Strip dock edge")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 16
                            rowSpacing: 10

                            // Overview window arrangement
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Controls.Label { text: i18n("Overview window layout"); font.pixelSize: 12; color: Kirigami.Theme.disabledTextColor }
                                Controls.ComboBox {
                                    Layout.fillWidth: true
                                    model: [i18n("Closest (preserve positions)"), i18n("Natural (balanced)"), i18n("Organized Grid")]
                                    currentIndex: root.vp.overviewLayoutMode !== undefined ? root.vp.overviewLayoutMode : 1
                                    onActivated: function(idx) { root.controller.updateViewportSettings({ overviewLayoutMode: idx }) }
                                }
                            }

                            // Overview hot-corner / screen edge trigger
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                readonly property var edgeOptions: [
                                    { id: -1, label: i18n("Disabled (hotkey only)") },
                                    { id: 7, label: i18n("Top-Left corner") },
                                    { id: 1, label: i18n("Top-Right corner") },
                                    { id: 5, label: i18n("Bottom-Left corner") },
                                    { id: 3, label: i18n("Bottom-Right corner") },
                                    { id: 0, label: i18n("Top edge") },
                                    { id: 4, label: i18n("Bottom edge") },
                                    { id: 6, label: i18n("Left edge") },
                                    { id: 2, label: i18n("Right edge") }
                                ]
                                Controls.Label { text: i18n("Overview screen-edge trigger"); font.pixelSize: 12; color: Kirigami.Theme.disabledTextColor }
                                Controls.ComboBox {
                                    Layout.fillWidth: true
                                    model: parent.edgeOptions
                                    textRole: "label"
                                    currentIndex: {
                                        var cur = root.vp.overviewScreenEdge !== undefined ? root.vp.overviewScreenEdge : 7
                                        for (var i = 0; i < parent.edgeOptions.length; ++i) {
                                            if (parent.edgeOptions[i].id === cur) return i
                                        }
                                        return 0
                                    }
                                    onActivated: function(idx) {
                                        root.controller.updateViewportSettings({ overviewScreenEdge: parent.edgeOptions[idx].id })
                                    }
                                }
                            }

                            // Virtual desktop switch animation
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                readonly property var animOptions: [
                                    { id: "slide", label: i18n("Slide (smooth grid pan)") },
                                    { id: "fade", label: i18n("Fade Desktop") },
                                    { id: "cube", label: i18n("Desktop Cube (3D)") },
                                    { id: "none", label: i18n("Instant (no animation)") }
                                ]
                                Controls.Label { text: i18n("Desktop switch animation"); font.pixelSize: 12; color: Kirigami.Theme.disabledTextColor }
                                Controls.ComboBox {
                                    Layout.fillWidth: true
                                    model: parent.animOptions
                                    textRole: "label"
                                    currentIndex: {
                                        var cur = root.vp.switchAnimation || "slide"
                                        for (var i = 0; i < parent.animOptions.length; ++i) {
                                            if (parent.animOptions[i].id === cur) return i
                                        }
                                        return 0
                                    }
                                    onActivated: function(idx) {
                                        root.controller.updateViewportSettings({ switchAnimation: parent.animOptions[idx].id })
                                    }
                                }
                            }

                            // Slide gap + OSD duration
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    Controls.Label { text: i18n("Slide desktop gap (px)"); font.pixelSize: 12; color: Kirigami.Theme.disabledTextColor }
                                    Controls.SpinBox {
                                        Layout.fillWidth: true
                                        from: 0; to: 100; stepSize: 5
                                        value: root.vp.slideHorizontalGap !== undefined ? root.vp.slideHorizontalGap : 45
                                        onValueModified: root.controller.updateViewportSettings({
                                            slideHorizontalGap: value,
                                            slideVerticalGap: value
                                        })
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    Controls.Label { text: i18n("OSD popup duration (ms)"); font.pixelSize: 12; color: Kirigami.Theme.disabledTextColor }
                                    Controls.SpinBox {
                                        Layout.fillWidth: true
                                        from: 250; to: 4000; stepSize: 250
                                        value: root.vp.osdDurationMs !== undefined ? root.vp.osdDurationMs : 1000
                                        onValueModified: root.controller.updateViewportSettings({ osdDurationMs: value })
                                    }
                                }
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 16

                            Controls.CheckBox {
                                text: i18n("Ignore minimized windows in Overview")
                                checked: !!root.vp.overviewIgnoreMinimized
                                onToggled: root.controller.updateViewportSettings({ overviewIgnoreMinimized: checked })
                            }
                            Controls.CheckBox {
                                text: i18n("Slide wallpaper with desktops")
                                checked: !!root.vp.slideBackground
                                onToggled: root.controller.updateViewportSettings({ slideBackground: checked })
                            }
                            Controls.CheckBox {
                                text: i18n("Show desktop switch OSD popup")
                                checked: root.vp.osdEnabled !== undefined ? !!root.vp.osdEnabled : true
                                onToggled: root.controller.updateViewportSettings({ osdEnabled: checked })
                            }
                            Controls.CheckBox {
                                text: i18n("Text-only OSD (hide mini grid)")
                                enabled: root.vp.osdEnabled !== undefined ? !!root.vp.osdEnabled : true
                                checked: !!root.vp.osdTextOnly
                                onToggled: root.controller.updateViewportSettings({ osdTextOnly: checked })
                            }
                        }

                        Kirigami.Separator { Layout.fillWidth: true }

                        // Virtual Desktop Strip preferred dock edge (Top / Bottom / Left / Right)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Controls.Label {
                                    text: i18n("Virtual Desktop Strip Dock Edge (PlasmaQoL Companion Widget)")
                                    font.weight: Font.Medium
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                    text: i18n("KWin's compiled-in Overview bar is fixed to the top, so PlasmaQoL's Desktop Grid Switcher widget lets you dock an interactive virtual desktop strip on Top, Bottom, Left, or Right.")
                                }
                            }

                            Repeater {
                                model: [
                                    { id: "top", label: i18n("Top") },
                                    { id: "bottom", label: i18n("Bottom") },
                                    { id: "left", label: i18n("Left") },
                                    { id: "right", label: i18n("Right") }
                                ]
                                delegate: Controls.Button {
                                    required property var modelData
                                    checkable: true
                                    checked: (root.vp.desktopBarEdge || "top") === modelData.id
                                    text: modelData.label
                                    onClicked: root.controller.updateViewportSettings({ desktopBarEdge: modelData.id })
                                }
                            }
                        }
                    }
                }

                // 2b) Alt+Tab Task Switcher Viewport section ([TabBox])
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: tabBoxCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: tabBoxCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "preferences-system-windows-switcher"
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Controls.Label {
                                    text: i18n("Alt+Tab Task Switcher Studio")
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    text: i18n("Design a custom user-space Alt+Tab layout (position, card style, close button, index badges) plus Primary & Alternative switcher rules")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        // Primary (Alt+Tab) vs Alternative (Alt+~) tab toggle
                        RowLayout {
                            id: tabBoxProfileBar
                            property int activeTab: 0 // 0 = Primary [TabBox], 1 = Alternative [TabBoxAlternative]
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: [
                                    { idx: 0, label: i18n("Primary (Alt+Tab)") },
                                    { idx: 1, label: i18n("Alternative (Secondary Switcher)") }
                                ]
                                delegate: Controls.Button {
                                    required property var modelData
                                    checkable: true
                                    checked: tabBoxProfileBar.activeTab === modelData.idx
                                    text: modelData.label
                                    onClicked: tabBoxProfileBar.activeTab = modelData.idx
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        // Layout selector (includes PlasmaQoL Custom + all 6 built-in KWin switchers)
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8

                            Repeater {
                                model: [
                                    { id: "plasmaqol_custom", label: i18n("★ PlasmaQoL Custom") },
                                    { id: "thumbnail_grid", label: i18n("Thumbnail Grid") },
                                    { id: "sidebar", label: i18n("Sidebar") },
                                    { id: "compact", label: i18n("Compact List") },
                                    { id: "big_icons", label: i18n("Large Icons") },
                                    { id: "coverswitch", label: i18n("Cover Switch (3D)") },
                                    { id: "flipswitch", label: i18n("Flip Switch (3D)") }
                                ]
                                delegate: Controls.Button {
                                    required property var modelData
                                    readonly property string activeLayoutId: tabBoxProfileBar.activeTab === 0
                                        ? (root.vp.tabBoxLayout || "thumbnail_grid")
                                        : (root.vp.tabBoxAltLayout || "compact")
                                    checkable: true
                                    checked: activeLayoutId === modelData.id
                                    highlighted: modelData.id === "plasmaqol_custom" && checked
                                    text: modelData.label
                                    onClicked: {
                                        if (tabBoxProfileBar.activeTab === 0) {
                                            root.controller.updateViewportSettings({ tabBoxLayout: modelData.id })
                                        } else {
                                            root.controller.updateViewportSettings({ tabBoxAltLayout: modelData.id })
                                        }
                                    }
                                }
                            }
                        }

                        // PlasmaQoL Custom Alt+Tab Designer (shown when PlasmaQoL Custom is selected!)
                        Rectangle {
                            readonly property bool usingCustom:
                                (tabBoxProfileBar.activeTab === 0 && (root.vp.tabBoxLayout || "") === "plasmaqol_custom") ||
                                (tabBoxProfileBar.activeTab === 1 && (root.vp.tabBoxAltLayout || "") === "plasmaqol_custom")
                            visible: usingCustom
                            Layout.fillWidth: true
                            implicitHeight: customTabCol.implicitHeight + 24
                            radius: 8
                            color: Kirigami.Theme.backgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.4)

                            ColumnLayout {
                                id: customTabCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 16

                                    // Left: Controls
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8
                                            Controls.Label {
                                                text: i18n("Card style:")
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                            }
                                            Repeater {
                                                model: [
                                                    { id: "grid", label: i18n("Thumbnails Grid") },
                                                    { id: "list", label: i18n("Compact List") },
                                                    { id: "dock", label: i18n("Icon Dock") }
                                                ]
                                                delegate: Controls.Button {
                                                    required property var modelData
                                                    checkable: true
                                                    checked: (root.vp.tabBoxCustomStyle || "grid") === modelData.id
                                                    text: modelData.label
                                                    onClicked: root.controller.updateViewportSettings({ tabBoxCustomStyle: modelData.id })
                                                }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8
                                            Controls.Label {
                                                text: i18n("Screen anchor:")
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                            }
                                            Repeater {
                                                model: [
                                                    { id: "center", label: i18n("Center") },
                                                    { id: "top", label: i18n("Top") },
                                                    { id: "bottom", label: i18n("Bottom") },
                                                    { id: "left", label: i18n("Left") },
                                                    { id: "right", label: i18n("Right") }
                                                ]
                                                delegate: Controls.Button {
                                                    required property var modelData
                                                    checkable: true
                                                    checked: (root.vp.tabBoxCustomPosition || "center") === modelData.id
                                                    text: modelData.label
                                                    onClicked: root.controller.updateViewportSettings({ tabBoxCustomPosition: modelData.id })
                                                }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            visible: (root.vp.tabBoxCustomStyle || "grid") === "grid"
                                            spacing: 10
                                            Controls.Label {
                                                text: i18n("Thumbnail width:")
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                            }
                                            Controls.Slider {
                                                Layout.preferredWidth: 160
                                                from: 160; to: 340; stepSize: 10
                                                value: root.vp.tabBoxCustomThumbWidth || 240
                                                onMoved: root.controller.updateViewportSettings({ tabBoxCustomThumbWidth: Math.round(value) })
                                            }
                                            Controls.Label {
                                                font.weight: Font.Medium
                                                text: (root.vp.tabBoxCustomThumbWidth || 240) + " px"
                                            }
                                        }

                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 14
                                            Controls.CheckBox {
                                                text: i18n("Show 1–9 index badges")
                                                checked: root.vp.tabBoxCustomShowNumbers !== undefined ? !!root.vp.tabBoxCustomShowNumbers : true
                                                onToggled: root.controller.updateViewportSettings({ tabBoxCustomShowNumbers: checked })
                                            }
                                            Controls.CheckBox {
                                                text: i18n("Show close (×) button")
                                                checked: root.vp.tabBoxCustomShowClose !== undefined ? !!root.vp.tabBoxCustomShowClose : true
                                                onToggled: root.controller.updateViewportSettings({ tabBoxCustomShowClose: checked })
                                            }
                                            Controls.CheckBox {
                                                text: i18n("Dim minimized windows")
                                                checked: root.vp.tabBoxCustomDimMinimized !== undefined ? !!root.vp.tabBoxCustomDimMinimized : true
                                                onToggled: root.controller.updateViewportSettings({ tabBoxCustomDimMinimized: checked })
                                            }
                                        }
                                    }

                                    // Right: Live Mini Monitor Anchor Preview
                                    Rectangle {
                                        Layout.preferredWidth: 168
                                        Layout.preferredHeight: 102
                                        radius: 8
                                        color: Kirigami.Theme.alternateBackgroundColor
                                        border.width: 1
                                        border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                              Kirigami.Theme.textColor.g,
                                                              Kirigami.Theme.textColor.b, 0.18)

                                        readonly property string previewPos: root.vp.tabBoxCustomPosition || "center"
                                        readonly property string previewStyle: root.vp.tabBoxCustomStyle || "grid"

                                        Rectangle {
                                            radius: 5
                                            width: parent.previewStyle === "list" ? 56 : 104
                                            height: parent.previewStyle === "list" ? 66 : (parent.previewStyle === "dock" ? 28 : 44)
                                            x: parent.previewPos === "left" ? 8
                                                : (parent.previewPos === "right" ? parent.width - width - 8 : (parent.width - width) / 2)
                                            y: parent.previewPos === "top" ? 8
                                                : (parent.previewPos === "bottom" ? parent.height - height - 8 : (parent.height - height) / 2)
                                            color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                           Kirigami.Theme.highlightColor.g,
                                                           Kirigami.Theme.highlightColor.b, 0.25)
                                            border.width: 1.5
                                            border.color: Kirigami.Theme.highlightColor

                                            Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                                            Behavior on y { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                                            Controls.Label {
                                                anchors.centerIn: parent
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                                text: "Alt+Tab"
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Primary Switcher Behavior & Ordering
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: tabBoxProfileBar.activeTab === 0
                            spacing: 10

                            Flow {
                                Layout.fillWidth: true
                                spacing: 16

                                Controls.CheckBox {
                                    text: i18n("Current virtual desktop only")
                                    checked: root.vp.tabBoxCurrentDesktopOnly !== undefined ? !!root.vp.tabBoxCurrentDesktopOnly : true
                                    onToggled: root.controller.updateViewportSettings({ tabBoxCurrentDesktopOnly: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Current monitor only")
                                    checked: !!root.vp.tabBoxCurrentScreenOnly
                                    onToggled: root.controller.updateViewportSettings({ tabBoxCurrentScreenOnly: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Only one window per application")
                                    checked: !!root.vp.tabBoxOneWindowPerApp
                                    onToggled: root.controller.updateViewportSettings({ tabBoxOneWindowPerApp: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Group minimized windows at the end")
                                    checked: (root.vp.tabBoxOrderMinimized || 0) === 1
                                    onToggled: root.controller.updateViewportSettings({ tabBoxOrderMinimized: checked ? 1 : 0 })
                                }
                                Controls.CheckBox {
                                    text: i18n("Highlight selected window")
                                    checked: root.vp.tabBoxHighlightWindows !== undefined ? !!root.vp.tabBoxHighlightWindows : true
                                    onToggled: root.controller.updateViewportSettings({ tabBoxHighlightWindows: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Include 'Show Desktop' entry")
                                    checked: !!root.vp.tabBoxShowDesktop
                                    onToggled: root.controller.updateViewportSettings({ tabBoxShowDesktop: checked })
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 14

                                Controls.Label {
                                    text: i18n("Window order:")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Button {
                                    checkable: true
                                    checked: (root.vp.tabBoxSwitchingMode || 0) === 0
                                    text: i18n("Recently Used")
                                    onClicked: root.controller.updateViewportSettings({ tabBoxSwitchingMode: 0 })
                                }
                                Controls.Button {
                                    checkable: true
                                    checked: (root.vp.tabBoxSwitchingMode || 0) === 1
                                    text: i18n("Stacking Order")
                                    onClicked: root.controller.updateViewportSettings({ tabBoxSwitchingMode: 1 })
                                }

                                Item { Layout.preferredWidth: 12 }

                                Controls.Label {
                                    text: i18n("Popup delay:")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Slider {
                                    Layout.preferredWidth: 150
                                    from: 0; to: 500; stepSize: 10
                                    value: root.vp.tabBoxDelayMs !== undefined ? root.vp.tabBoxDelayMs : 90
                                    onMoved: root.controller.updateViewportSettings({ tabBoxDelayMs: Math.round(value) })
                                }
                                Controls.Label {
                                    font.weight: Font.Medium
                                    text: (root.vp.tabBoxDelayMs !== undefined ? root.vp.tabBoxDelayMs : 90) + " ms"
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }

                        // Alternative Switcher Behavior ([TabBoxAlternative])
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: tabBoxProfileBar.activeTab === 1
                            spacing: 10

                            Flow {
                                Layout.fillWidth: true
                                spacing: 16

                                Controls.CheckBox {
                                    text: i18n("Current virtual desktop only (uncheck to switch across ALL desktops)")
                                    checked: !!root.vp.tabBoxAltCurrentDesktopOnly
                                    onToggled: root.controller.updateViewportSettings({ tabBoxAltCurrentDesktopOnly: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Only one window per application")
                                    checked: !!root.vp.tabBoxAltOneWindowPerApp
                                    onToggled: root.controller.updateViewportSettings({ tabBoxAltOneWindowPerApp: checked })
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Controls.Label {
                                    text: i18n("Alternative order:")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Button {
                                    checkable: true
                                    checked: (root.vp.tabBoxAltSwitchingMode || 0) === 0
                                    text: i18n("Recently Used")
                                    onClicked: root.controller.updateViewportSettings({ tabBoxAltSwitchingMode: 0 })
                                }
                                Controls.Button {
                                    checkable: true
                                    checked: (root.vp.tabBoxAltSwitchingMode || 0) === 1
                                    text: i18n("Stacking Order")
                                    onClicked: root.controller.updateViewportSettings({ tabBoxAltSwitchingMode: 1 })
                                }
                                Item { Layout.fillWidth: true }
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

                // 4) Virtual Desktop Switch & Overview Hotkeys Hub
                Rectangle {
                    visible: root.vdesktopHotkeys.length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.bottomMargin: 16
                    implicitHeight: vdHkCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: vdHkCol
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
                                    text: i18n("Virtual Desktop & Overview Hotkeys")
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                    text: i18n("Click any shortcut pill below to rebind KWin's virtual desktop, Overview, or Grid View hotkeys live")
                                }
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 10
                            rowSpacing: 8

                            Repeater {
                                model: root.vdesktopHotkeys
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: vhkRow.implicitHeight + 12
                                    radius: 6
                                    color: Kirigami.Theme.backgroundColor
                                    border.width: 1
                                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                          Kirigami.Theme.textColor.g,
                                                          Kirigami.Theme.textColor.b, 0.1)

                                    RowLayout {
                                        id: vhkRow
                                        anchors.fill: parent
                                        anchors.margins: 6
                                        spacing: 8

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            text: modelData.actionName
                                        }

                                        Controls.Button {
                                            text: modelData.displayKeys
                                            onClicked: {
                                                vdesktopHotkeyDialog.targetComp = modelData.componentId
                                                vdesktopHotkeyDialog.targetAction = modelData.actionId
                                                vdesktopHotkeyDialog.targetName = modelData.actionName
                                                vdesktopHotkeyDialog.open()
                                            }
                                        }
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
        id: vdesktopHotkeyDialog
        property string targetComp: ""
        property string targetAction: ""
        property string targetName: ""

        title: i18n("Record Hotkey — %1", targetName)
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: 420
        standardButtons: Controls.Dialog.Cancel
        onOpened: vdCaptureBox.forceActiveFocus()

        contentItem: ColumnLayout {
            spacing: 12

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: i18n("Press the new key combination now (e.g. Meta+1, Meta+W, Ctrl+F8). Press Escape to cancel.")
            }

            Rectangle {
                id: vdCaptureBox
                Layout.fillWidth: true
                implicitHeight: 54
                radius: 8
                focus: true
                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                               Kirigami.Theme.highlightColor.g,
                               Kirigami.Theme.highlightColor.b, 0.14)
                border.width: 2
                border.color: Kirigami.Theme.highlightColor

                Controls.Label {
                    anchors.centerIn: parent
                    font.weight: Font.DemiBold
                    text: i18n("Listening for key combination…")
                }

                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Escape) {
                        vdesktopHotkeyDialog.close()
                        event.accepted = true
                        return
                    }
                    var seq = root.controller.formatKeyEvent(event.key, event.modifiers)
                    if (seq && seq.length > 0 && root.shortcutsController) {
                        root.shortcutsController.setShortcut(vdesktopHotkeyDialog.targetComp,
                                                             vdesktopHotkeyDialog.targetAction, [seq])
                        vdesktopHotkeyDialog.close()
                        event.accepted = true
                    }
                }
            }
        }
    }
}
