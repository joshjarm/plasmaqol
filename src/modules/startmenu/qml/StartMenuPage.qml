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

    // Active left-pane selection:
    //   "__favorites__" | "__all__" | "__hidden__" | "__customized__" | "<Category>" | "custom:<Name>"
    property string activeSection: "__favorites__"
    property string activeTitle: i18n("Favorites")
    property string activeIcon: "bookmarks"
    property string activeComment: ""
    property bool activeIsCustomCategory: false
    property bool activeHasOverride: false
    property bool activeCanEditCategory: false
    property bool useGridView: true
    property string favoritesSearch: ""

    // Click-and-hold Drag & Drop state (shared across Grid, List, and Left Sidebar drop targets)
    property bool dragActive: false
    property string dragMode: ""        // "favorite-reorder" | "app-item"
    property string dragDesktopId: ""
    property string dragAppName: ""
    property string dragAppIcon: "application-x-executable"
    property int dragFromIndex: -1

    // App picker modal state (reused for both "Pin to Favorites" and "Add to Custom Category")
    property string pickerMode: "favorites" // "favorites" | "custom-category"
    property string pickerQuery: ""
    property var pickerResults: []

    // Move-to-category popup target
    property string moveTargetDesktopId: ""
    property string moveTargetName: ""

    function beginDrag(mode, desktopId, appName, appIcon, fromIndex, globalX, globalY) {
        dragMode = mode
        dragDesktopId = desktopId
        dragAppName = appName
        dragAppIcon = appIcon || "application-x-executable"
        dragFromIndex = fromIndex
        dragGhost.x = globalX - dragGhost.width / 2
        dragGhost.y = globalY - dragGhost.height / 2
        dragActive = true
    }

    function updateDrag(globalX, globalY) {
        if (!dragActive) return
        dragGhost.x = globalX - dragGhost.width / 2
        dragGhost.y = globalY - dragGhost.height / 2
    }

    function finishDrag(cancelled) {
        if (!dragActive) return
        if (!cancelled) {
            dragGhost.Drag.drop()
        }
        dragActive = false
        dragMode = ""
        dragDesktopId = ""
        dragAppName = ""
        dragFromIndex = -1
    }

    function syncActiveCategoryMeta() {
        if (!controller) return
        var locs = controller.menuLocations || []
        for (var i = 0; i < locs.length; ++i) {
            if (locs[i].id === activeSection) {
                activeTitle = locs[i].label
                activeIcon = locs[i].icon || "applications-other"
                activeComment = locs[i].comment || ""
                activeIsCustomCategory = !!locs[i].isCustom
                activeHasOverride = !!locs[i].hasOverride
                activeCanEditCategory = !!locs[i].canEdit
                return
            }
        }
    }

    function selectSection(sectionId, title, iconName, isCustom, comment, hasOverride, canEdit) {
        activeSection = sectionId
        activeTitle = title
        activeIcon = iconName || "applications-other"
        activeComment = comment || ""
        activeIsCustomCategory = !!isCustom
        activeHasOverride = !!hasOverride
        activeCanEditCategory = !!canEdit
        if (!controller) return

        if (sectionId === "__favorites__") {
            useGridView = true
            return
        }
        if (sectionId === "__all__") {
            controller.filterMode = "visible"
            controller.categoryFilter = "__all__"
        } else if (sectionId === "__hidden__") {
            controller.filterMode = "hidden"
            controller.categoryFilter = "__all__"
        } else if (sectionId === "__customized__") {
            controller.filterMode = "customized"
            controller.categoryFilter = "__all__"
        } else {
            controller.filterMode = "visible"
            controller.categoryFilter = sectionId
        }
    }

    function openAppPicker(mode) {
        pickerMode = mode
        pickerQuery = ""
        pickerResults = controller ? controller.searchInstallableApps("", mode === "favorites") : []
        appPickerDialog.open()
    }

    function refreshPicker() {
        pickerResults = controller ? controller.searchInstallableApps(pickerQuery, pickerMode === "favorites") : []
    }

    function filteredFavorites() {
        var list = controller ? (controller.favorites || []) : []
        var q = favoritesSearch.trim().toLowerCase()
        if (q.length === 0) return list
        var out = []
        for (var i = 0; i < list.length; ++i) {
            var item = list[i]
            if ((item.name || "").toLowerCase().indexOf(q) >= 0 ||
                (item.desktopId || "").toLowerCase().indexOf(q) >= 0 ||
                (item.primaryCategory || "").toLowerCase().indexOf(q) >= 0) {
                out.push(item)
            }
        }
        return out
    }

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
        function onCountsChanged() {
            root.syncActiveCategoryMeta()
        }
        function onFavoritesChanged() {
            if (appPickerDialog.opened && root.pickerMode === "favorites") {
                root.refreshPicker()
            }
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

    EditCategoryDialog {
        id: editCategoryDialog
        controller: root.controller
        onCategoryUpdated: function(catId, newLabel, newIcon, isCustom) {
            root.syncActiveCategoryMeta()
        }
        onCategoryDeleted: function(catId) {
            if (root.activeSection === catId) {
                root.selectSection("__favorites__", i18n("Favorites"), "bookmarks", false, "", false, false)
            }
        }
    }

    // Move-to-category menu
    Controls.Menu {
        id: moveCategoryMenu
        title: i18n("Move to Category")

        Repeater {
            model: root.controller ? root.controller.moveCategoryTargets : []
            delegate: Controls.MenuItem {
                required property var modelData
                text: modelData.label
                icon.name: modelData.icon
                onTriggered: {
                    if (root.moveTargetDesktopId.length > 0) {
                        root.controller.moveAppToCategory(root.moveTargetDesktopId, modelData.id)
                    }
                }
            }
        }
    }

    // Create custom Start Menu category dialog
    Controls.Dialog {
        id: newCategoryDialog
        title: i18n("New Start Menu Category")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 440, 440)
        standardButtons: Controls.Dialog.NoButton

        property string catName: ""
        property string catIcon: "folder-bookmark"
        readonly property var iconPresets: [
            "folder-bookmark", "package", "applications-development", "applications-games",
            "applications-graphics", "applications-internet", "applications-science",
            "utilities-terminal", "starred-symbolic", "applications-other"
        ]

        onOpened: {
            catName = ""
            catIcon = "folder-bookmark"
            catNameField.forceActiveFocus()
        }

        contentItem: ColumnLayout {
            spacing: 12

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
                text: i18n("Creates a real Kickoff Start Menu folder in ~/.config/menus/applications-kmenuedit.menu.")
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Controls.Label { text: i18n("Category name"); font.weight: Font.Medium }
                Controls.TextField {
                    id: catNameField
                    Layout.fillWidth: true
                    placeholderText: i18n("e.g. Streaming, Emulators, Work")
                    text: newCategoryDialog.catName
                    onTextEdited: newCategoryDialog.catName = text
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Controls.Label { text: i18n("Icon"); font.weight: Font.Medium }
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: newCategoryDialog.iconPresets
                        delegate: Controls.AbstractButton {
                            required property string modelData
                            readonly property bool chosen: newCategoryDialog.catIcon === modelData
                            implicitWidth: 38
                            implicitHeight: 38
                            onClicked: newCategoryDialog.catIcon = modelData
                            background: Rectangle {
                                radius: 7
                                color: chosen
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                              Kirigami.Theme.highlightColor.g,
                                              Kirigami.Theme.highlightColor.b, 0.2)
                                    : Kirigami.Theme.alternateBackgroundColor
                                border.width: chosen ? 2 : 1
                                border.color: chosen
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)
                            }
                            contentItem: Kirigami.Icon {
                                anchors.centerIn: parent
                                width: 22
                                height: 22
                                source: modelData
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                Controls.Button {
                    text: i18n("Cancel")
                    onClicked: newCategoryDialog.close()
                }
                Controls.Button {
                    text: i18n("Create Category")
                    icon.name: "list-add"
                    enabled: newCategoryDialog.catName.trim().length > 0
                    onClicked: {
                        var createdName = newCategoryDialog.catName.trim()
                        var createdIcon = newCategoryDialog.catIcon
                        if (root.controller.createCustomCategory(createdName, createdIcon)) {
                            root.selectSection("custom:" + createdName, createdName, createdIcon, true, "", false, true)
                            newCategoryDialog.close()
                        }
                    }
                }
            }
        }
    }

    // Searchable app picker (Pin to Favorites OR Add App to Custom Category)
    Controls.Dialog {
        id: appPickerDialog
        title: root.pickerMode === "favorites"
            ? i18n("Pin Application to Favorites")
            : i18n("Add Application to \"%1\"", root.activeTitle)
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 500, 500)
        height: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.height - 64 : 520, 520)
        standardButtons: Controls.Dialog.Close

        contentItem: ColumnLayout {
            spacing: 10

            Kirigami.SearchField {
                Layout.fillWidth: true
                placeholderText: i18n("Type an application name…")
                text: root.pickerQuery
                onTextChanged: {
                    root.pickerQuery = text
                    root.refreshPicker()
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: root.pickerResults
                Controls.ScrollBar.vertical: Controls.ScrollBar {}

                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width - 8
                    implicitHeight: 50
                    radius: 7
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.1)

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10

                        Kirigami.Icon {
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 28
                            source: modelData.iconName
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Controls.Label {
                                text: modelData.name
                                textFormat: Text.PlainText
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Controls.Label {
                                text: modelData.primaryCategory
                                textFormat: Text.PlainText
                                font.pixelSize: 11
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        Controls.Button {
                            text: root.pickerMode === "favorites" ? i18n("Pin") : i18n("Add")
                            icon.name: root.pickerMode === "favorites" ? "bookmarks" : "list-add"
                            onClicked: {
                                if (root.pickerMode === "favorites") {
                                    root.controller.addFavorite(modelData.desktopId)
                                } else {
                                    root.controller.moveAppToCategory(modelData.desktopId, root.activeSection)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Compact top bar
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            Layout.topMargin: 18
            Layout.bottomMargin: 12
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
                    text: i18n("Drag icons to reorder Favorites or drop apps into any Start Menu category — click any category's pencil icon to rename or re-icon it")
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
                Controls.ToolTip.text: i18n("Rescan Start Menu & Favorites (F5)")
                onClicked: root.controller.refresh()
            }
        }

        // Inline banner
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            Layout.bottomMargin: visible ? 10 : 0
            visible: root.bannerMessage.length > 0
            text: root.bannerMessage
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) root.bannerMessage = ""
            }
        }

        // Kickoff-style 2-pane split workspace
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            Layout.bottomMargin: 18
            spacing: 16

            // LEFT PANE: Mirrors Plasma Kickoff locations (also Drop Targets for dragged apps!)
            Rectangle {
                Layout.preferredWidth: 250
                Layout.minimumWidth: 230
                Layout.fillHeight: true
                radius: 10
                color: Kirigami.Theme.alternateBackgroundColor
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.12)

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    // Favorites (with DropArea so dragging any app onto Favorites pins it!)
                    Controls.AbstractButton {
                        id: favNavBtn
                        readonly property bool selected: root.activeSection === "__favorites__"
                        readonly property bool dropHover: favNavDrop.containsDrag

                        Layout.fillWidth: true
                        implicitHeight: 36
                        onClicked: root.selectSection("__favorites__", i18n("Favorites"), "bookmarks", false, "", false, false)

                        DropArea {
                            id: favNavDrop
                            anchors.fill: parent
                            keys: ["app-item"]
                            onDropped: {
                                if (root.dragDesktopId.length > 0) {
                                    root.controller.addFavorite(root.dragDesktopId)
                                }
                            }
                        }

                        background: Rectangle {
                            radius: 7
                            color: favNavBtn.dropHover
                                ? Qt.rgba(Kirigami.Theme.positiveTextColor.r,
                                          Kirigami.Theme.positiveTextColor.g,
                                          Kirigami.Theme.positiveTextColor.b, 0.24)
                                : (favNavBtn.selected
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                              Kirigami.Theme.highlightColor.g,
                                              Kirigami.Theme.highlightColor.b, 0.22)
                                    : (favNavBtn.hovered
                                        ? Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.07)
                                        : "transparent"))
                            border.width: (favNavBtn.selected || favNavBtn.dropHover) ? 1.5 : 0
                            border.color: favNavBtn.dropHover
                                ? Kirigami.Theme.positiveTextColor
                                : Kirigami.Theme.highlightColor
                        }

                        contentItem: RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 9

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "bookmarks"
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                text: favNavBtn.dropHover ? i18n("Drop to Pin Favorite") : i18n("Favorites")
                                font.weight: (favNavBtn.selected || favNavBtn.dropHover) ? Font.DemiBold : Font.Medium
                                elide: Text.ElideRight
                            }

                            Controls.Label {
                                text: String(root.controller ? root.controller.favoritesCount : 0)
                                font.pixelSize: 11
                                color: favNavBtn.selected
                                    ? Kirigami.Theme.highlightColor
                                    : Kirigami.Theme.disabledTextColor
                            }
                        }
                    }

                    // All Applications
                    Controls.AbstractButton {
                        id: allNavBtn
                        readonly property bool selected: root.activeSection === "__all__"

                        Layout.fillWidth: true
                        implicitHeight: 36
                        onClicked: root.selectSection("__all__", i18n("All Applications"), "view-list-icons", false, "", false, false)

                        background: Rectangle {
                            radius: 7
                            color: allNavBtn.selected
                                ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                          Kirigami.Theme.highlightColor.g,
                                          Kirigami.Theme.highlightColor.b, 0.22)
                                : (allNavBtn.hovered
                                    ? Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.07)
                                    : "transparent")
                            border.width: allNavBtn.selected ? 1 : 0
                            border.color: Kirigami.Theme.highlightColor
                        }

                        contentItem: RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 9

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "view-list-icons"
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                text: i18n("All Applications")
                                font.weight: allNavBtn.selected ? Font.DemiBold : Font.Medium
                                elide: Text.ElideRight
                            }

                            Controls.Label {
                                text: String(root.controller ? root.controller.visibleCount : 0)
                                font.pixelSize: 11
                                color: allNavBtn.selected
                                    ? Kirigami.Theme.highlightColor
                                    : Kirigami.Theme.disabledTextColor
                            }
                        }
                    }

                    // Divider
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        Layout.bottomMargin: 2
                        implicitHeight: 1
                        color: Qt.rgba(Kirigami.Theme.textColor.r,
                                       Kirigami.Theme.textColor.g,
                                       Kirigami.Theme.textColor.b, 0.1)
                    }

                    Controls.Label {
                        Layout.leftMargin: 10
                        Layout.bottomMargin: 2
                        text: root.dragActive ? i18n("DROP ON A CATEGORY TO MOVE") : i18n("START MENU CATEGORIES")
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        font.letterSpacing: 0.6
                        color: root.dragActive ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                    }

                    // Scrollable Kickoff categories (each is a Drop target + has inline Edit button!)
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 2
                        rightMargin: catNavBar.size < 1 ? catNavBar.width : 0 // keeps the counts readable
                        model: root.controller ? root.controller.menuLocations : []
                        Controls.ScrollBar.vertical: Controls.ScrollBar {
                            id: catNavBar
                            policy: Controls.ScrollBar.AsNeeded
                        }

                        delegate: Item {
                            id: catNavItem
                            required property var modelData
                            readonly property bool selected: root.activeSection === modelData.id
                            readonly property bool dropHover: catNavDrop.containsDrag

                            width: ListView.view.width - ListView.view.rightMargin
                            height: 35

                            DropArea {
                                id: catNavDrop
                                anchors.fill: parent
                                keys: ["app-item", "favorite-reorder"]
                                onDropped: {
                                    if (root.dragDesktopId.length > 0) {
                                        root.controller.moveAppToCategory(root.dragDesktopId, modelData.id)
                                    }
                                }
                            }

                            Rectangle {
                                anchors.fill: parent
                                radius: 7
                                color: catNavItem.dropHover
                                    ? Qt.rgba(Kirigami.Theme.positiveTextColor.r,
                                              Kirigami.Theme.positiveTextColor.g,
                                              Kirigami.Theme.positiveTextColor.b, 0.24)
                                    : (catNavItem.selected
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.22)
                                        : (catNavHover.hovered
                                            ? Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.07)
                                            : "transparent"))
                                border.width: (catNavItem.selected || catNavItem.dropHover) ? 1.5 : 0
                                border.color: catNavItem.dropHover
                                    ? Kirigami.Theme.positiveTextColor
                                    : Kirigami.Theme.highlightColor

                                HoverHandler { id: catNavHover }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: root.selectSection(
                                        modelData.id, modelData.label, modelData.icon,
                                        modelData.isCustom, modelData.comment,
                                        modelData.hasOverride, modelData.canEdit)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 6
                                    spacing: 8

                                    Kirigami.Icon {
                                        Layout.preferredWidth: 18
                                        Layout.preferredHeight: 18
                                        source: modelData.icon
                                    }

                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: modelData.label
                                        textFormat: Text.PlainText
                                        font.weight: (catNavItem.selected || catNavItem.dropHover) ? Font.DemiBold : Font.Normal
                                        elide: Text.ElideRight
                                    }

                                    Rectangle {
                                        visible: !!modelData.isCustom || !!modelData.hasOverride
                                        implicitWidth: 6
                                        implicitHeight: 6
                                        radius: 3
                                        color: modelData.isCustom
                                            ? Kirigami.Theme.positiveTextColor
                                            : Kirigami.Theme.highlightColor
                                    }

                                    Controls.ToolButton {
                                        visible: !!modelData.canEdit && (catNavHover.hovered || catNavItem.selected)
                                        implicitWidth: 24
                                        implicitHeight: 24
                                        icon.name: "document-edit"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Rename or change icon of \"%1\"", modelData.label)
                                        onClicked: editCategoryDialog.openForCategory(
                                            modelData.id, modelData.label, modelData.icon,
                                            modelData.comment, modelData.isCustom, modelData.hasOverride)
                                    }

                                    Controls.Label {
                                        text: String(modelData.count)
                                        font.pixelSize: 11
                                        color: catNavItem.selected
                                            ? Kirigami.Theme.highlightColor
                                            : Kirigami.Theme.disabledTextColor
                                    }
                                }
                            }
                        }
                    }

                    // Bottom maintenance views + New Category button
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: 2
                        Layout.bottomMargin: 2
                        implicitHeight: 1
                        color: Qt.rgba(Kirigami.Theme.textColor.r,
                                       Kirigami.Theme.textColor.g,
                                       Kirigami.Theme.textColor.b, 0.1)
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Controls.Button {
                            Layout.fillWidth: true
                            flat: root.activeSection !== "__hidden__"
                            highlighted: root.activeSection === "__hidden__"
                            text: i18n("Hidden (%1)", root.controller ? root.controller.hiddenCount : 0)
                            font.pixelSize: 11
                            onClicked: root.selectSection("__hidden__", i18n("Hidden Apps"), "view-hidden", false, "", false, false)
                        }

                        Controls.Button {
                            Layout.fillWidth: true
                            flat: root.activeSection !== "__customized__"
                            highlighted: root.activeSection === "__customized__"
                            text: i18n("Edited (%1)", root.controller ? root.controller.customizedCount : 0)
                            font.pixelSize: 11
                            onClicked: root.selectSection("__customized__", i18n("Customized Apps"), "document-edit", false, "", false, false)
                        }
                    }

                    Controls.Button {
                        Layout.fillWidth: true
                        text: i18n("New Category")
                        icon.name: "list-add"
                        onClicked: newCategoryDialog.open()
                    }
                }
            }

            // RIGHT PANE: Visual Favorites Organizer OR Selected Category View
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 10
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.025)
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.1)

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 12

                    // Context Header
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Kirigami.Icon {
                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            source: root.activeIcon
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Kirigami.Heading {
                                level: 3
                                text: root.activeTitle
                                textFormat: Text.PlainText
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: root.activeSection === "__favorites__"
                                    ? i18n("Hold and drag any icon to reorder your Kickoff Favorites, or drag onto a category on the left")
                                    : (root.activeComment.length > 0
                                        ? root.activeComment
                                        : i18n("Hold and drag any app onto Favorites or another category on the left, or click Edit Category"))
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        Controls.Button {
                            visible: root.activeCanEditCategory
                            text: i18n("Edit Category")
                            icon.name: "document-edit"
                            onClicked: editCategoryDialog.openForCategory(
                                root.activeSection, root.activeTitle, root.activeIcon,
                                root.activeComment, root.activeIsCustomCategory, root.activeHasOverride)
                        }

                        Controls.Button {
                            visible: root.activeSection === "__favorites__"
                            text: i18n("Pin App")
                            icon.name: "list-add"
                            highlighted: true
                            onClicked: root.openAppPicker("favorites")
                        }

                        Controls.Button {
                            visible: root.activeIsCustomCategory
                            text: i18n("Add App")
                            icon.name: "list-add"
                            onClicked: root.openAppPicker("custom-category")
                        }

                        // Grid / List toggle
                        RowLayout {
                            spacing: 2
                            Controls.ToolButton {
                                icon.name: "view-grid"
                                checkable: true
                                checked: root.useGridView
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: i18n("Kickoff Grid View")
                                onClicked: root.useGridView = true
                            }
                            Controls.ToolButton {
                                icon.name: "view-list-details"
                                checkable: true
                                checked: !root.useGridView
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: i18n("Detailed List View")
                                onClicked: root.useGridView = false
                            }
                        }

                        Kirigami.SearchField {
                            Layout.preferredWidth: 200
                            placeholderText: root.activeSection === "__favorites__"
                                ? i18n("Filter favorites…")
                                : i18n("Search in %1…", root.activeTitle)
                            text: root.activeSection === "__favorites__"
                                ? root.favoritesSearch
                                : (root.controller ? root.controller.searchQuery : "")
                            onTextChanged: {
                                if (root.activeSection === "__favorites__") {
                                    root.favoritesSearch = text
                                } else if (root.controller) {
                                    root.controller.searchQuery = text
                                }
                            }
                        }
                    }

                    // ================================================================
                    // VIEW A: FAVORITES ORGANIZER (Drag-and-Drop Grid or Ordered List)
                    // ================================================================
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: root.activeSection === "__favorites__"

                        readonly property var favItems: root.filteredFavorites()

                        // Grid View (Kickoff-style visual tiles with click-and-drag reorder!)
                        GridView {
                            id: favGrid
                            anchors.fill: parent
                            visible: root.useGridView && parent.favItems.length > 0
                            clip: true
                            interactive: !root.dragActive
                            cellWidth: Math.max(132, Math.floor((width - 14) / Math.max(2, Math.floor((width - 14) / 142))))
                            cellHeight: 138
                            model: parent.favItems
                            Controls.ScrollBar.vertical: Controls.ScrollBar {}

                            delegate: Item {
                                id: favGridDelegate
                                required property var modelData
                                readonly property bool isDraggedSelf:
                                    root.dragActive && root.dragMode === "favorite-reorder" && root.dragFromIndex === modelData.index
                                readonly property bool isDropTarget:
                                    favTileDrop.containsDrag && !isDraggedSelf

                                width: favGrid.cellWidth
                                height: favGrid.cellHeight

                                DropArea {
                                    id: favTileDrop
                                    anchors.fill: parent
                                    keys: ["favorite-reorder"]
                                    onDropped: {
                                        if (root.dragFromIndex >= 0 && root.dragFromIndex !== modelData.index) {
                                            root.controller.moveFavorite(root.dragFromIndex, modelData.index)
                                        }
                                    }
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 5
                                    radius: 9
                                    opacity: favGridDelegate.isDraggedSelf ? 0.35 : 1.0
                                    color: favGridDelegate.isDropTarget
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.18)
                                        : Kirigami.Theme.alternateBackgroundColor
                                    border.width: favGridDelegate.isDropTarget ? 2 : 1
                                    border.color: (favGridDelegate.isDropTarget || favTileHover.hovered)
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                                    HoverHandler { id: favTileHover }

                                    // Click-and-hold / drag gesture handler (sits beneath the small tool buttons)
                                    MouseArea {
                                        anchors.fill: parent
                                        preventStealing: true
                                        cursorShape: root.dragActive ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                        pressAndHoldInterval: 150
                                        property real pressX: 0
                                        property real pressY: 0
                                        property bool started: false

                                        onPressed: function(mouse) {
                                            pressX = mouse.x
                                            pressY = mouse.y
                                            started = false
                                        }
                                        onPressAndHold: function(mouse) {
                                            if (root.favoritesSearch.trim().length > 0) return
                                            started = true
                                            var pt = mapToItem(root, mouse.x, mouse.y)
                                            root.beginDrag("favorite-reorder", modelData.desktopId, modelData.name,
                                                           modelData.iconName, modelData.index, pt.x, pt.y)
                                        }
                                        onPositionChanged: function(mouse) {
                                            if (!pressed) return
                                            var pt = mapToItem(root, mouse.x, mouse.y)
                                            if (!started) {
                                                var dx = mouse.x - pressX
                                                var dy = mouse.y - pressY
                                                if ((dx * dx + dy * dy) > 64) {
                                                    started = true
                                                    var mode = root.favoritesSearch.trim().length > 0 ? "app-item" : "favorite-reorder"
                                                    root.beginDrag(mode, modelData.desktopId, modelData.name,
                                                                   modelData.iconName, modelData.index, pt.x, pt.y)
                                                }
                                            }
                                            if (started) {
                                                root.updateDrag(pt.x, pt.y)
                                            }
                                        }
                                        onReleased: {
                                            if (started) {
                                                root.finishDrag()
                                                started = false
                                            }
                                        }
                                        onCanceled: {
                                            if (started) {
                                                root.finishDrag(true)
                                                started = false
                                            }
                                        }
                                    }

                                    // Position pill (#1, #2...)
                                    Rectangle {
                                        anchors.top: parent.top
                                        anchors.left: parent.left
                                        anchors.margins: 6
                                        radius: 4
                                        implicitHeight: 18
                                        implicitWidth: idxLbl.implicitWidth + 8
                                        color: favGridDelegate.isDropTarget
                                            ? Kirigami.Theme.highlightColor
                                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.08)
                                        Controls.Label {
                                            id: idxLbl
                                            anchors.centerIn: parent
                                            text: favGridDelegate.isDropTarget ? i18n("Drop") : ("#" + (modelData.index + 1))
                                            font.pixelSize: 10
                                            font.weight: favGridDelegate.isDropTarget ? Font.Bold : Font.Normal
                                            color: favGridDelegate.isDropTarget
                                                ? Kirigami.Theme.highlightedTextColor
                                                : Kirigami.Theme.disabledTextColor
                                        }
                                    }

                                    // Unpin star button (top-right)
                                    Controls.ToolButton {
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.margins: 2
                                        implicitWidth: 26
                                        implicitHeight: 26
                                        icon.name: "rating"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Unpin from Favorites")
                                        onClicked: root.controller.removeFavorite(modelData.desktopId)
                                    }

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.topMargin: 20
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        anchors.bottomMargin: 6
                                        spacing: 4

                                        Kirigami.Icon {
                                            Layout.alignment: Qt.AlignHCenter
                                            Layout.preferredWidth: 42
                                            Layout.preferredHeight: 42
                                            source: modelData.iconName
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignHCenter
                                            text: modelData.name
                                            textFormat: Text.PlainText
                                            font.pixelSize: 12
                                            font.weight: Font.Medium
                                            maximumLineCount: 2
                                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                            elide: Text.ElideRight
                                        }

                                        Item { Layout.fillHeight: true }

                                        // Reorder & Edit strip
                                        RowLayout {
                                            Layout.alignment: Qt.AlignHCenter
                                            spacing: 2
                                            visible: root.favoritesSearch.trim().length === 0

                                            Controls.ToolButton {
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                icon.name: "go-previous"
                                                enabled: modelData.index > 0
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: i18n("Move earlier")
                                                onClicked: root.controller.moveFavorite(modelData.index, modelData.index - 1)
                                            }
                                            Controls.ToolButton {
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                icon.name: "go-next"
                                                enabled: modelData.index < (root.controller.favoritesCount - 1)
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: i18n("Move later")
                                                onClicked: root.controller.moveFavorite(modelData.index, modelData.index + 1)
                                            }
                                            Controls.ToolButton {
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                visible: !modelData.isMissing
                                                icon.name: "document-edit"
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: i18n("Edit app entry")
                                                onClicked: editDialog.openForEntry(
                                                    modelData.desktopId, modelData.name, modelData.comment,
                                                    modelData.iconName, modelData.categories, modelData.hidden,
                                                    modelData.hasOverride, modelData.isUserOnly)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // List View for Favorites (also supports drag-and-drop reorder!)
                        ListView {
                            id: favList
                            anchors.fill: parent
                            visible: !root.useGridView && parent.favItems.length > 0
                            clip: true
                            interactive: !root.dragActive
                            spacing: 6
                            model: parent.favItems
                            Controls.ScrollBar.vertical: Controls.ScrollBar {}

                            delegate: Rectangle {
                                required property var modelData
                                readonly property bool isDraggedSelf:
                                    root.dragActive && root.dragMode === "favorite-reorder" && root.dragFromIndex === modelData.index
                                readonly property bool isDropTarget:
                                    favRowDrop.containsDrag && !isDraggedSelf

                                width: favList.width - 10
                                implicitHeight: 56
                                radius: 8
                                opacity: isDraggedSelf ? 0.35 : 1.0
                                color: isDropTarget
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                              Kirigami.Theme.highlightColor.g,
                                              Kirigami.Theme.highlightColor.b, 0.16)
                                    : Kirigami.Theme.alternateBackgroundColor
                                border.width: isDropTarget ? 2 : 1
                                border.color: isDropTarget
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.12)

                                DropArea {
                                    id: favRowDrop
                                    anchors.fill: parent
                                    keys: ["favorite-reorder"]
                                    onDropped: {
                                        if (root.dragFromIndex >= 0 && root.dragFromIndex !== modelData.index) {
                                            root.controller.moveFavorite(root.dragFromIndex, modelData.index)
                                        }
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    preventStealing: true
                                    cursorShape: root.dragActive ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                    pressAndHoldInterval: 150
                                    property real pressX: 0
                                    property real pressY: 0
                                    property bool started: false

                                    onPressed: function(mouse) { pressX = mouse.x; pressY = mouse.y; started = false }
                                    onPressAndHold: function(mouse) {
                                        if (root.favoritesSearch.trim().length > 0) return
                                        started = true
                                        var pt = mapToItem(root, mouse.x, mouse.y)
                                        root.beginDrag("favorite-reorder", modelData.desktopId, modelData.name,
                                                       modelData.iconName, modelData.index, pt.x, pt.y)
                                    }
                                    onPositionChanged: function(mouse) {
                                        if (!pressed) return
                                        var pt = mapToItem(root, mouse.x, mouse.y)
                                        if (!started) {
                                            var dx = mouse.x - pressX
                                            var dy = mouse.y - pressY
                                            if ((dx * dx + dy * dy) > 64) {
                                                started = true
                                                var mode = root.favoritesSearch.trim().length > 0 ? "app-item" : "favorite-reorder"
                                                root.beginDrag(mode, modelData.desktopId, modelData.name,
                                                               modelData.iconName, modelData.index, pt.x, pt.y)
                                            }
                                        }
                                        if (started) root.updateDrag(pt.x, pt.y)
                                    }
                                    onReleased: { if (started) { root.finishDrag(); started = false } }
                                    onCanceled: { if (started) { root.finishDrag(true); started = false } }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 10
                                    spacing: 10

                                    Kirigami.Icon {
                                        Layout.preferredWidth: 16
                                        Layout.preferredHeight: 16
                                        source: "handle-sort"
                                        opacity: 0.55
                                    }

                                    Controls.Label {
                                        Layout.preferredWidth: 28
                                        text: "#" + (modelData.index + 1)
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                        color: Kirigami.Theme.disabledTextColor
                                    }

                                    Kirigami.Icon {
                                        Layout.preferredWidth: 30
                                        Layout.preferredHeight: 30
                                        source: modelData.iconName
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        Controls.Label {
                                            text: modelData.name
                                            textFormat: Text.PlainText
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        Controls.Label {
                                            text: modelData.comment.length > 0 ? modelData.comment : modelData.primaryCategory
                                            textFormat: Text.PlainText
                                            font.pixelSize: 11
                                            color: Kirigami.Theme.disabledTextColor
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Controls.ToolButton {
                                        visible: root.favoritesSearch.trim().length === 0
                                        icon.name: "go-top"
                                        enabled: modelData.index > 0
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Move to top")
                                        onClicked: root.controller.moveFavorite(modelData.index, 0)
                                    }
                                    Controls.ToolButton {
                                        visible: root.favoritesSearch.trim().length === 0
                                        icon.name: "go-up"
                                        enabled: modelData.index > 0
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Move up")
                                        onClicked: root.controller.moveFavorite(modelData.index, modelData.index - 1)
                                    }
                                    Controls.ToolButton {
                                        visible: root.favoritesSearch.trim().length === 0
                                        icon.name: "go-down"
                                        enabled: modelData.index < (root.controller.favoritesCount - 1)
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Move down")
                                        onClicked: root.controller.moveFavorite(modelData.index, modelData.index + 1)
                                    }
                                    Controls.Button {
                                        text: i18n("Unpin")
                                        icon.name: "edit-delete"
                                        onClicked: root.controller.removeFavorite(modelData.desktopId)
                                    }
                                }
                            }
                        }

                        Kirigami.PlaceholderMessage {
                            anchors.centerIn: parent
                            width: Math.min(parent.width - 40, 380)
                            visible: parent.favItems.length === 0
                            icon.name: "bookmarks"
                            text: root.favoritesSearch.trim().length > 0
                                ? i18n("No Favorites match \"%1\"", root.favoritesSearch)
                                : i18n("No Favorites pinned yet")
                            explanation: i18n("Click \"Pin App\" above, star any app, or drag an app onto Favorites on the left.")
                        }
                    }

                    // ================================================================
                    // VIEW B: CATEGORY / ALL APPS / HIDDEN / CUSTOMIZED VIEW
                    // ================================================================
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: root.activeSection !== "__favorites__"

                        // Kickoff-style Grid View for Categories (hold & drag any app onto Favorites or a Category!)
                        GridView {
                            id: catGrid
                            anchors.fill: parent
                            visible: root.useGridView && count > 0
                            clip: true
                            interactive: !root.dragActive
                            cellWidth: Math.max(132, Math.floor((width - 14) / Math.max(2, Math.floor((width - 14) / 142))))
                            cellHeight: 138
                            model: root.controller.model
                            Controls.ScrollBar.vertical: Controls.ScrollBar {}

                            delegate: Item {
                                required property string desktopId
                                required property string name
                                required property string comment
                                required property string iconName
                                required property var categories
                                required property string primaryCategory
                                required property bool hidden
                                required property bool hasOverride
                                required property bool isUserOnly
                                required property bool isFavorite
                                required property string sourceKind

                                readonly property bool isDraggedSelf:
                                    root.dragActive && root.dragDesktopId === desktopId

                                width: catGrid.cellWidth
                                height: catGrid.cellHeight

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 5
                                    radius: 9
                                    color: Kirigami.Theme.alternateBackgroundColor
                                    opacity: isDraggedSelf ? 0.35 : (hidden ? 0.65 : 1.0)
                                    border.width: 1
                                    border.color: catTileHover.hovered
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                                    HoverHandler { id: catTileHover }

                                    MouseArea {
                                        anchors.fill: parent
                                        preventStealing: true
                                        cursorShape: root.dragActive ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                        pressAndHoldInterval: 150
                                        property real pressX: 0
                                        property real pressY: 0
                                        property bool started: false

                                        onPressed: function(mouse) { pressX = mouse.x; pressY = mouse.y; started = false }
                                        onPressAndHold: function(mouse) {
                                            started = true
                                            var pt = mapToItem(root, mouse.x, mouse.y)
                                            root.beginDrag("app-item", desktopId, name, iconName, -1, pt.x, pt.y)
                                        }
                                        onPositionChanged: function(mouse) {
                                            if (!pressed) return
                                            var pt = mapToItem(root, mouse.x, mouse.y)
                                            if (!started) {
                                                var dx = mouse.x - pressX
                                                var dy = mouse.y - pressY
                                                if ((dx * dx + dy * dy) > 64) {
                                                    started = true
                                                    root.beginDrag("app-item", desktopId, name, iconName, -1, pt.x, pt.y)
                                                }
                                            }
                                            if (started) root.updateDrag(pt.x, pt.y)
                                        }
                                        onReleased: { if (started) { root.finishDrag(); started = false } }
                                        onCanceled: { if (started) { root.finishDrag(true); started = false } }
                                    }

                                    // Star / Favorite toggle (top-right)
                                    Controls.ToolButton {
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.margins: 2
                                        implicitWidth: 26
                                        implicitHeight: 26
                                        icon.name: isFavorite ? "rating" : "rating-unrated"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: isFavorite
                                            ? i18n("Unpin from Favorites")
                                            : i18n("Pin to Favorites")
                                        onClicked: root.controller.toggleFavorite(desktopId)
                                    }

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.topMargin: 20
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        anchors.bottomMargin: 6
                                        spacing: 4

                                        Kirigami.Icon {
                                            Layout.alignment: Qt.AlignHCenter
                                            Layout.preferredWidth: 42
                                            Layout.preferredHeight: 42
                                            source: iconName
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignHCenter
                                            text: name
                                            textFormat: Text.PlainText
                                            font.pixelSize: 12
                                            font.weight: Font.Medium
                                            maximumLineCount: 2
                                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                            elide: Text.ElideRight
                                        }

                                        Item { Layout.fillHeight: true }

                                        RowLayout {
                                            Layout.alignment: Qt.AlignHCenter
                                            spacing: 2

                                            Controls.ToolButton {
                                                id: gridMoveBtn
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                icon.name: "edit-move"
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: i18n("Move to another category")
                                                onClicked: {
                                                    root.moveTargetDesktopId = desktopId
                                                    root.moveTargetName = name
                                                    moveCategoryMenu.popup(gridMoveBtn, 0, gridMoveBtn.height)
                                                }
                                            }
                                            Controls.ToolButton {
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                icon.name: hidden ? "view-visible" : "view-hidden"
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: hidden ? i18n("Unhide app") : i18n("Hide from Start Menu")
                                                onClicked: root.controller.toggleHidden(desktopId)
                                            }
                                            Controls.ToolButton {
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                icon.name: "document-edit"
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: i18n("Edit name, icon & categories")
                                                onClicked: editDialog.openForEntry(
                                                    desktopId, name, comment, iconName, categories, hidden, hasOverride, isUserOnly)
                                            }
                                            Controls.ToolButton {
                                                visible: root.activeIsCustomCategory
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                icon.name: "list-remove"
                                                Controls.ToolTip.visible: hovered
                                                Controls.ToolTip.text: i18n("Remove from \"%1\"", root.activeTitle)
                                                onClicked: root.controller.removeAppFromCustomCategory(
                                                    desktopId, root.activeSection.substring(7))
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Clean Detailed List View for Categories (also draggable onto sidebar!)
                        ListView {
                            id: listView
                            anchors.fill: parent
                            visible: !root.useGridView && count > 0
                            clip: true
                            interactive: !root.dragActive
                            spacing: 6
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
                                required property bool isFavorite
                                required property string sourceKind

                                width: listView.width - 10
                                implicitHeight: 58
                                radius: 8
                                color: Kirigami.Theme.alternateBackgroundColor
                                opacity: (root.dragActive && root.dragDesktopId === desktopId) ? 0.35 : (hidden ? 0.68 : 1.0)
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.12)

                                MouseArea {
                                    anchors.fill: parent
                                    preventStealing: true
                                    cursorShape: root.dragActive ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                    pressAndHoldInterval: 150
                                    property real pressX: 0
                                    property real pressY: 0
                                    property bool started: false

                                    onPressed: function(mouse) { pressX = mouse.x; pressY = mouse.y; started = false }
                                    onPressAndHold: function(mouse) {
                                        started = true
                                        var pt = mapToItem(root, mouse.x, mouse.y)
                                        root.beginDrag("app-item", desktopId, name, iconName, -1, pt.x, pt.y)
                                    }
                                    onPositionChanged: function(mouse) {
                                        if (!pressed) return
                                        var pt = mapToItem(root, mouse.x, mouse.y)
                                        if (!started) {
                                            var dx = mouse.x - pressX
                                            var dy = mouse.y - pressY
                                            if ((dx * dx + dy * dy) > 64) {
                                                started = true
                                                root.beginDrag("app-item", desktopId, name, iconName, -1, pt.x, pt.y)
                                            }
                                        }
                                        if (started) root.updateDrag(pt.x, pt.y)
                                    }
                                    onReleased: { if (started) { root.finishDrag(); started = false } }
                                    onCanceled: { if (started) { root.finishDrag(true); started = false } }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 10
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
                                                textFormat: Text.PlainText
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                                Layout.maximumWidth: 280
                                            }

                                            Rectangle {
                                                visible: hasOverride
                                                radius: 8
                                                implicitHeight: 18
                                                implicitWidth: edLbl.implicitWidth + 10
                                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                               Kirigami.Theme.highlightColor.g,
                                                               Kirigami.Theme.highlightColor.b, 0.16)
                                                Controls.Label {
                                                    id: edLbl
                                                    anchors.centerIn: parent
                                                    text: i18n("Edited")
                                                    font.pixelSize: 10
                                                    font.weight: Font.DemiBold
                                                    color: Kirigami.Theme.highlightColor
                                                }
                                            }

                                            Item { Layout.fillWidth: true }
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            elide: Text.ElideRight
                                            text: comment.length > 0 ? comment : primaryCategory
                                            textFormat: Text.PlainText
                                        }
                                    }

                                    Controls.ToolButton {
                                        icon.name: isFavorite ? "rating" : "rating-unrated"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: isFavorite
                                            ? i18n("Unpin from Favorites")
                                            : i18n("Pin to Favorites")
                                        onClicked: root.controller.toggleFavorite(desktopId)
                                    }

                                    Controls.ToolButton {
                                        id: rowMoveBtn
                                        icon.name: "edit-move"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Move to category")
                                        onClicked: {
                                            root.moveTargetDesktopId = desktopId
                                            root.moveTargetName = name
                                            moveCategoryMenu.popup(rowMoveBtn, 0, rowMoveBtn.height)
                                        }
                                    }

                                    Controls.ToolButton {
                                        icon.name: hidden ? "view-visible" : "view-hidden"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: hidden ? i18n("Unhide") : i18n("Hide from Start Menu")
                                        onClicked: root.controller.toggleHidden(desktopId)
                                    }

                                    Controls.Button {
                                        text: i18n("Edit")
                                        icon.name: "document-edit"
                                        onClicked: editDialog.openForEntry(
                                            desktopId, name, comment, iconName, categories, hidden, hasOverride, isUserOnly)
                                    }

                                    Controls.ToolButton {
                                        visible: root.activeIsCustomCategory
                                        icon.name: "list-remove"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Remove from \"%1\"", root.activeTitle)
                                        onClicked: root.controller.removeAppFromCustomCategory(
                                            desktopId, root.activeSection.substring(7))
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

                        Kirigami.PlaceholderMessage {
                            anchors.centerIn: parent
                            width: Math.min(parent.width - 40, 380)
                            visible: listView.count === 0
                            icon.name: root.activeIcon
                            text: i18n("No applications here")
                            explanation: root.activeIsCustomCategory
                                ? i18n("Click \"Add App\" above or drag any application here to populate this custom Start Menu category.")
                                : i18n("Try clearing the search box or choosing another Start Menu location.")
                        }
                    }
                }
            }
        }
    }

    // Floating drag preview ghost (follows cursor across Grid, List, and Left Sidebar!)
    Rectangle {
        id: dragGhost
        z: 9999
        visible: root.dragActive
        width: Math.min(220, ghostRow.implicitWidth + 24)
        height: 46
        radius: 10
        color: Kirigami.Theme.backgroundColor
        opacity: 0.94
        border.width: 2
        border.color: Kirigami.Theme.highlightColor

        Drag.active: root.dragActive
        Drag.hotSpot.x: width / 2
        Drag.hotSpot.y: height / 2
        Drag.keys: root.dragMode.length > 0 ? [root.dragMode] : []

        RowLayout {
            id: ghostRow
            anchors.centerIn: parent
            spacing: 8

            Kirigami.Icon {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                source: root.dragAppIcon
            }

            Controls.Label {
                text: root.dragAppName
                textFormat: Text.PlainText
                font.weight: Font.DemiBold
                font.pixelSize: 12
                elide: Text.ElideRight
                Layout.maximumWidth: 155
            }
        }
    }
}
