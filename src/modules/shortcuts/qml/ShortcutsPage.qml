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

    // Top-level scope: "global" | "local"
    property string activeScope: "global"

    // Global scope state
    property string activeViewId: "kwin"
    property string activeTitle: i18n("KWin")
    property string activeIcon: "preferences-system-windows"
    property bool showUnassigned: false

    // App-Specific scope state
    property string activeLocalKey: ""
    property string activeLocalName: ""
    property string activeLocalIcon: "application-x-executable"
    property string activeLocalKdeAppId: ""
    property string activeLocalDesktopId: ""
    property bool localOverridesOnly: false
    property string localSearchQuery: ""
    property var currentScopedList: []
    property var currentNativeList: []

    function selectGlobalSmartView(viewId, title, iconName) {
        activeViewId = viewId
        activeTitle = title
        activeIcon = iconName
        if (!controller) return

        controller.componentFilter = "__all__"
        controller.subCategoryFilter = "all"
        if (viewId === "__customized__") {
            controller.filterMode = "customized"
        } else if (viewId === "__conflicts__") {
            controller.filterMode = "conflicts"
        } else {
            controller.filterMode = root.showUnassigned ? "all" : "assigned"
        }
    }

    function selectGlobalComponent(compId, title, iconName) {
        activeViewId = compId
        activeTitle = title
        activeIcon = iconName || "preferences-desktop-keyboard-shortcut"
        if (!controller) return

        controller.componentFilter = compId
        controller.subCategoryFilter = "all"
        controller.filterMode = root.showUnassigned ? "all" : "assigned"
    }

    function syncUnassignedToggle() {
        if (!controller) return
        if (activeViewId === "__customized__" || activeViewId === "__conflicts__") return
        controller.filterMode = showUnassigned ? "all" : "assigned"
    }

    function selectLocalApp(appObj) {
        if (!appObj) {
            activeLocalKey = ""
            activeLocalName = ""
            activeLocalIcon = "application-x-executable"
            activeLocalKdeAppId = ""
            activeLocalDesktopId = ""
            refreshLocalLists()
            return
        }
        activeLocalKey = appObj.matchKey || ""
        activeLocalName = appObj.name || ""
        activeLocalIcon = appObj.icon || "application-x-executable"
        activeLocalKdeAppId = appObj.kdeAppId || ""
        activeLocalDesktopId = appObj.targetDesktopId || ""
        refreshLocalLists()
    }

    function ensureLocalSelection() {
        if (!controller) return
        var apps = controller.localApps || []
        if (apps.length === 0) {
            selectLocalApp(null)
            return
        }
        for (var i = 0; i < apps.length; ++i) {
            if (apps[i].matchKey === activeLocalKey) {
                selectLocalApp(apps[i])
                return
            }
        }
        selectLocalApp(apps[0])
    }

    function refreshLocalLists() {
        if (!controller || activeLocalKey.length === 0) {
            currentScopedList = []
            currentNativeList = []
            return
        }
        currentScopedList = controller.appScopedShortcutsForApp(activeLocalKey, localSearchQuery)
        currentNativeList = activeLocalKdeAppId.length > 0
            ? controller.kxmlGuiActionsForApp(activeLocalKdeAppId, localSearchQuery, localOverridesOnly)
            : []
    }

    Component.onCompleted: {
        if (controller) {
            var hasKwin = false
            var comps = controller.components || []
            for (var i = 0; i < comps.length; ++i) {
                if (comps[i].id === "kwin") {
                    hasKwin = true
                    break
                }
            }
            if (hasKwin) {
                selectGlobalComponent("kwin", i18n("KWin"), "preferences-system-windows")
            } else {
                selectGlobalSmartView("__assigned__", i18n("All Active"), "preferences-desktop-keyboard-shortcut")
            }
            ensureLocalSelection()
        }
    }

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
        function onLocalShortcutsChanged() {
            root.ensureLocalSelection()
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
        onLocalUpdated: root.refreshLocalLists()
    }

    NewShortcutDialog {
        id: newShortcutDialog
        controller: root.controller
        onShortcutCreated: function(createdAsGlobal, focusId) {
            if (createdAsGlobal) {
                root.activeScope = "global"
                root.showUnassigned = true
                if (focusId === "group:commands") {
                    root.selectGlobalComponent("group:commands", i18n("Custom Commands"), "utilities-terminal")
                } else {
                    root.selectGlobalComponent(focusId, focusId, "application-x-executable")
                }
            } else {
                root.activeScope = "local"
                var apps = root.controller ? (root.controller.localApps || []) : []
                for (var i = 0; i < apps.length; ++i) {
                    if (apps[i].targetDesktopId === focusId) {
                        root.selectLocalApp(apps[i])
                        return
                    }
                }
                root.ensureLocalSelection()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // =====================================================================
        // CLEAN HEADER WITH PROMINENT GLOBAL VS APP-SPECIFIC SCOPE SWITCHER
        // =====================================================================
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            Layout.topMargin: 20
            Layout.bottomMargin: 16
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Kirigami.Heading {
                    text: i18n("Shortcuts")
                    level: 1
                    font.weight: Font.DemiBold
                }
                Controls.Label {
                    text: root.activeScope === "global"
                        ? i18n("Global shortcuts work anywhere across KDE Plasma")
                        : i18n("App-specific shortcuts only apply while you are inside that application")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            // Segmented Scope Switcher (Global | App-Specific)
            Rectangle {
                radius: 9
                implicitHeight: 38
                implicitWidth: segRow.implicitWidth + 8
                color: Kirigami.Theme.alternateBackgroundColor
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.12)

                RowLayout {
                    id: segRow
                    anchors.centerIn: parent
                    spacing: 4

                    Repeater {
                        model: [
                            { id: "global", label: i18n("Global"), icon: "globe", count: root.controller ? root.controller.assignedCount : 0 },
                            { id: "local", label: i18n("App-Specific"), icon: "window-symbolic", count: root.controller ? (root.controller.localApps || []).length : 0 }
                        ]
                        delegate: Controls.AbstractButton {
                            id: segBtn
                            required property var modelData
                            readonly property bool selected: root.activeScope === modelData.id
                            implicitHeight: 30
                            leftPadding: 14
                            rightPadding: 14
                            onClicked: {
                                root.activeScope = modelData.id
                                if (modelData.id === "local") root.ensureLocalSelection()
                            }

                            background: Rectangle {
                                radius: 6
                                color: segBtn.selected
                                    ? Kirigami.Theme.highlightColor
                                    : (segBtn.hovered
                                        ? Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.08)
                                        : "transparent")
                            }

                            contentItem: RowLayout {
                                spacing: 6
                                Kirigami.Icon {
                                    Layout.preferredWidth: 15
                                    Layout.preferredHeight: 15
                                    source: segBtn.modelData.icon
                                    color: segBtn.selected ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                                }
                                Controls.Label {
                                    text: segBtn.modelData.label
                                    textFormat: Text.PlainText
                                    font.weight: segBtn.selected ? Font.DemiBold : Font.Medium
                                    font.pixelSize: 13
                                    color: segBtn.selected ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                                }
                            }
                        }
                    }
                }
            }

            Controls.Button {
                text: i18n("New Shortcut")
                icon.name: "list-add"
                highlighted: true
                onClicked: {
                    if (root.activeScope === "local") {
                        newShortcutDialog.openFresh(
                            false, root.activeLocalDesktopId, root.activeLocalName, root.activeLocalIcon)
                    } else {
                        newShortcutDialog.openFresh(true, "", "", "")
                    }
                }
            }

            Controls.ToolButton {
                id: ioMenuBtn
                icon.name: "document-export"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Export or import global shortcuts")
                onClicked: ioMenu.popup(ioMenuBtn, 0, ioMenuBtn.height)

                Controls.Menu {
                    id: ioMenu
                    Controls.MenuItem {
                        text: i18n("Export customized shortcuts to JSON…")
                        icon.name: "document-export"
                        onTriggered: { root.exportCustomOnly = true; exportDialog.open() }
                    }
                    Controls.MenuItem {
                        text: i18n("Export all shortcuts to JSON…")
                        icon.name: "document-export"
                        onTriggered: { root.exportCustomOnly = false; exportDialog.open() }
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
                Controls.ToolTip.text: i18n("Reload shortcuts (F5)")
                onClicked: root.controller.refresh()
            }
        }

        // Hairline top divider
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Qt.rgba(Kirigami.Theme.textColor.r,
                           Kirigami.Theme.textColor.g,
                           Kirigami.Theme.textColor.b, 0.09)
        }

        // Inline banner
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            Layout.topMargin: visible ? 10 : 0
            visible: root.bannerMessage.length > 0
            text: root.bannerMessage
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) root.bannerMessage = ""
            }
        }

        // =====================================================================
        // SCOPE A: GLOBAL SHORTCUTS (Clean 2-Pane Split, No Heavy Box Clutter)
        // =====================================================================
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.activeScope === "global"
            spacing: 0

            // Subtle Left Rail
            Rectangle {
                Layout.preferredWidth: 244
                Layout.fillHeight: true
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.025)

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4

                    Repeater {
                        model: [
                            { id: "__assigned__", label: i18n("All Active"), icon: "preferences-desktop-keyboard-shortcut", count: root.controller ? root.controller.assignedCount : 0, alert: false },
                            { id: "__customized__", label: i18n("Modified"), icon: "document-edit", count: root.controller ? root.controller.customCount : 0, alert: false },
                            { id: "__conflicts__", label: i18n("Conflicts"), icon: "dialog-warning", count: root.controller ? root.controller.conflictCount : 0, alert: (root.controller ? root.controller.conflictCount : 0) > 0 }
                        ]
                        delegate: Controls.AbstractButton {
                            id: gSmartBtn
                            required property var modelData
                            readonly property bool selected: root.activeViewId === modelData.id
                            Layout.fillWidth: true
                            implicitHeight: 34
                            onClicked: root.selectGlobalSmartView(modelData.id, modelData.label, modelData.icon)

                            background: Rectangle {
                                radius: 7
                                color: gSmartBtn.selected
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.18)
                                    : (gSmartBtn.hovered ? Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.06) : "transparent")
                            }
                            contentItem: RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 9
                                Kirigami.Icon { Layout.preferredWidth: 16; Layout.preferredHeight: 16; source: gSmartBtn.modelData.icon }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: gSmartBtn.modelData.label
                                    textFormat: Text.PlainText
                                    font.weight: gSmartBtn.selected ? Font.DemiBold : Font.Medium
                                    elide: Text.ElideRight
                                }
                                Controls.Label {
                                    text: String(gSmartBtn.modelData.count)
                                    font.pixelSize: 11
                                    font.weight: gSmartBtn.modelData.alert ? Font.Bold : Font.Normal
                                    color: gSmartBtn.modelData.alert
                                        ? Kirigami.Theme.negativeTextColor
                                        : (gSmartBtn.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor)
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        Layout.bottomMargin: 4
                        implicitHeight: 1
                        color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.08)
                    }

                    Controls.ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

                        ColumnLayout {
                            width: parent.width
                            spacing: 12

                            Repeater {
                                model: root.controller ? root.controller.sidebarGroups : []
                                delegate: ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Controls.Label {
                                        Layout.leftMargin: 10
                                        text: modelData.title
                                        textFormat: Text.PlainText
                                        font.pixelSize: 10
                                        font.weight: Font.Bold
                                        font.letterSpacing: 0.7
                                        color: Kirigami.Theme.disabledTextColor
                                    }

                                    Repeater {
                                        model: modelData.items || []
                                        delegate: Controls.AbstractButton {
                                            id: gCompBtn
                                            required property var modelData
                                            readonly property bool selected: root.activeViewId === modelData.id
                                            Layout.fillWidth: true
                                            implicitHeight: 33
                                            onClicked: root.selectGlobalComponent(modelData.id, modelData.name, modelData.icon)

                                            background: Rectangle {
                                                radius: 7
                                                color: gCompBtn.selected
                                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.18)
                                                    : (gCompBtn.hovered ? Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.06) : "transparent")
                                            }
                                            contentItem: RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                spacing: 9
                                                Kirigami.Icon { Layout.preferredWidth: 16; Layout.preferredHeight: 16; source: gCompBtn.modelData.icon }
                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    text: gCompBtn.modelData.name
                                                    textFormat: Text.PlainText
                                                    font.weight: gCompBtn.selected ? Font.DemiBold : Font.Normal
                                                    elide: Text.ElideRight
                                                }
                                                Rectangle {
                                                    visible: gCompBtn.modelData.conflictCount > 0
                                                    implicitWidth: 6; implicitHeight: 6; radius: 3
                                                    color: Kirigami.Theme.negativeTextColor
                                                }
                                                Controls.Label {
                                                    text: String(gCompBtn.modelData.assignedCount)
                                                    font.pixelSize: 11
                                                    color: gCompBtn.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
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

            // Vertical hairline divider
            Rectangle {
                Layout.fillHeight: true
                implicitWidth: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.09)
            }

            // Right Workspace (Airy flat rows with hairline separators)
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                Layout.topMargin: 16
                Layout.bottomMargin: 14
                spacing: 12

                // Focused toolbar
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Kirigami.Icon { Layout.preferredWidth: 22; Layout.preferredHeight: 22; source: root.activeIcon }

                    Kirigami.Heading {
                        level: 3
                        text: root.activeTitle
                        textFormat: Text.PlainText
                        font.weight: Font.DemiBold
                    }

                    Controls.Label {
                        text: String(globalList.count)
                        font.pixelSize: 12
                        color: Kirigami.Theme.disabledTextColor
                    }

                    Item { Layout.fillWidth: true }

                    Controls.CheckBox {
                        visible: root.activeViewId !== "__customized__" && root.activeViewId !== "__conflicts__"
                        text: i18n("Show unassigned")
                        checked: root.showUnassigned
                        onToggled: {
                            root.showUnassigned = checked
                            root.syncUnassignedToggle()
                        }
                    }

                    Kirigami.SearchField {
                        Layout.preferredWidth: 230
                        placeholderText: i18n("Search action or key…")
                        text: root.controller ? root.controller.searchQuery : ""
                        onTextChanged: { if (root.controller) root.controller.searchQuery = text }
                    }
                }

                // KWin sub-filter pills
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.activeViewId === "kwin"
                    spacing: 6

                    Repeater {
                        model: [
                            { id: "all", label: i18n("All") },
                            { id: "windows", label: i18n("Windows") },
                            { id: "desktops", label: i18n("Virtual Desktops") },
                            { id: "tiling", label: i18n("Tiling & Snapping") },
                            { id: "effects", label: i18n("Overview & Effects") }
                        ]
                        delegate: Controls.AbstractButton {
                            id: subPill
                            required property var modelData
                            readonly property bool selected: root.controller && root.controller.subCategoryFilter === modelData.id
                            implicitHeight: 28
                            leftPadding: 12; rightPadding: 12
                            onClicked: root.controller.subCategoryFilter = modelData.id
                            background: Rectangle {
                                radius: 14
                                color: subPill.selected
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.16)
                                    : (subPill.hovered ? Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.06) : "transparent")
                            }
                            contentItem: Controls.Label {
                                text: subPill.modelData.label
                                font.pixelSize: 12
                                font.weight: subPill.selected ? Font.DemiBold : Font.Normal
                                color: subPill.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                }

                // Breathable Flat List with Hairline Dividers
                ListView {
                    id: globalList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.controller.model
                    Controls.ScrollBar.vertical: Controls.ScrollBar {}

                    delegate: Item {
                        id: gRow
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
                        required property bool isServiceShortcut
                        required property bool isCommandShortcut
                        required property string commandExec
                        required property string iconName

                        readonly property bool showComponentContext:
                            root.activeViewId === "__assigned__" ||
                            root.activeViewId === "__customized__" ||
                            root.activeViewId === "__conflicts__" ||
                            root.activeViewId.indexOf("group:") === 0

                        width: globalList.width - 10
                        height: Math.max(50, gRowInner.implicitHeight + 16)

                        HoverHandler { id: gRowHover }

                        Rectangle {
                            anchors.fill: parent
                            radius: 7
                            color: hasConflict
                                ? Qt.rgba(Kirigami.Theme.negativeTextColor.r, Kirigami.Theme.negativeTextColor.g, Kirigami.Theme.negativeTextColor.b, 0.07)
                                : (gRowHover.hovered
                                    ? Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.045)
                                    : "transparent")
                        }

                        // Subtle bottom hairline
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 1
                            color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.06)
                        }

                        RowLayout {
                            id: gRowInner
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 12

                            Kirigami.Icon {
                                visible: gRow.showComponentContext || isCommandShortcut || isServiceShortcut
                                Layout.preferredWidth: 20
                                Layout.preferredHeight: 20
                                source: iconName
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Controls.Label {
                                        text: actionName
                                        textFormat: Text.PlainText
                                        font.weight: Font.Medium
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                        Layout.maximumWidth: 380
                                    }
                                    Controls.Label {
                                        visible: gRow.showComponentContext
                                        text: componentName
                                        textFormat: Text.PlainText
                                        font.pixelSize: 11
                                        color: Kirigami.Theme.disabledTextColor
                                    }
                                    Rectangle {
                                        visible: isCustom && !isCommandShortcut
                                        implicitWidth: 6; implicitHeight: 6; radius: 3
                                        color: Kirigami.Theme.highlightColor
                                    }
                                    Item { Layout.fillWidth: true }
                                }

                                Controls.Label {
                                    visible: isCommandShortcut && commandExec.length > 0
                                    Layout.fillWidth: true
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                    elide: Text.ElideRight
                                    text: "$ " + commandExec
                                }

                                Controls.Label {
                                    visible: hasConflict && conflictSummary.length > 0
                                    Layout.fillWidth: true
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.negativeTextColor
                                    elide: Text.ElideRight
                                    text: i18n("Conflict: %1", conflictSummary)
                                }
                            }

                            // Hover-revealed subtle utility buttons (keeps rows calm!)
                            RowLayout {
                                spacing: 2
                                opacity: gRowHover.hovered ? 1.0 : 0.0
                                Behavior on opacity { NumberAnimation { duration: 110 } }

                                Controls.ToolButton {
                                    visible: isCustom && !isServiceShortcut
                                    icon.name: "edit-undo"
                                    implicitWidth: 28; implicitHeight: 28
                                    Controls.ToolTip.visible: hovered
                                    Controls.ToolTip.text: i18n("Reset default (%1)", defaultKeysLabel)
                                    onClicked: root.controller.resetShortcutToDefault(componentId, actionId)
                                }
                                Controls.ToolButton {
                                    visible: isAssigned
                                    icon.name: "edit-clear"
                                    implicitWidth: 28; implicitHeight: 28
                                    Controls.ToolTip.visible: hovered
                                    Controls.ToolTip.text: i18n("Clear shortcut")
                                    onClicked: root.controller.clearShortcut(componentId, actionId)
                                }
                                Controls.ToolButton {
                                    visible: isServiceShortcut
                                    icon.name: "edit-delete"
                                    implicitWidth: 28; implicitHeight: 28
                                    Controls.ToolTip.visible: hovered
                                    Controls.ToolTip.text: i18n("Remove shortcut")
                                    onClicked: root.controller.deleteCustomShortcut(componentId, actionId)
                                }
                            }

                            // Right-aligned tactile keycap button (click directly to rebind!)
                            Controls.AbstractButton {
                                id: gKeyBtn
                                implicitHeight: 30
                                implicitWidth: Math.max(96, gKeyRow.implicitWidth + 14)
                                rightPadding: 6
                                onClicked: captureDialog.openForAction(
                                    componentId, componentName, actionId, actionName, activeKeys, defaultKeysLabel)
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: i18n("Click to record hotkey")

                                background: Rectangle {
                                    radius: 6
                                    color: gKeyBtn.hovered
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.14)
                                        : "transparent"
                                }

                                contentItem: RowLayout {
                                    id: gKeyRow
                                    spacing: 6

                                    Item { Layout.fillWidth: true }

                                    Controls.Label {
                                        visible: activeKeys.length === 0
                                        text: i18n("Set key…")
                                        font.pixelSize: 12
                                        color: gRowHover.hovered ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                                    }

                                    Repeater {
                                        model: activeKeys
                                        delegate: RowLayout {
                                            required property string modelData
                                            spacing: 3
                                            Repeater {
                                                model: root.controller.keyParts(modelData)
                                                delegate: Rectangle {
                                                    required property string modelData
                                                    radius: 5
                                                    implicitHeight: 24
                                                    implicitWidth: gkLbl.implicitWidth + 14
                                                    color: Kirigami.Theme.alternateBackgroundColor
                                                    border.width: 1
                                                    border.color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.2)
                                                    Controls.Label {
                                                        id: gkLbl
                                                        anchors.centerIn: parent
                                                        text: modelData
                                                        font.family: "monospace"
                                                        font.pixelSize: 11
                                                        font.weight: Font.DemiBold
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Kirigami.PlaceholderMessage {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 48, 380)
                        visible: globalList.count === 0
                        icon.name: root.activeIcon
                        text: root.activeViewId === "__conflicts__"
                            ? i18n("No conflicting global shortcuts")
                            : i18n("No shortcuts shown here")
                        explanation: !root.showUnassigned
                            ? i18n("Enable \"Show unassigned\" above or click \"New Shortcut\" to create one.")
                            : i18n("Try clearing your search filter.")
                    }
                }
            }
        }

        // =====================================================================
        // SCOPE B: APP-SPECIFIC SHORTCUTS (Native KDE Local + App-Scoped Commands)
        // =====================================================================
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.activeScope === "local"
            spacing: 0

            // Left Pane: Applications with local / app-scoped shortcuts
            Rectangle {
                Layout.preferredWidth: 244
                Layout.fillHeight: true
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.025)

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    Controls.Label {
                        Layout.leftMargin: 8
                        text: i18n("APPLICATIONS")
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        font.letterSpacing: 0.7
                        color: Kirigami.Theme.disabledTextColor
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        model: root.controller ? root.controller.localApps : []
                        Controls.ScrollBar.vertical: Controls.ScrollBar {}

                        delegate: Controls.AbstractButton {
                            id: lAppBtn
                            required property var modelData
                            readonly property bool selected: root.activeLocalKey === modelData.matchKey
                            width: ListView.view.width
                            implicitHeight: 40
                            onClicked: root.selectLocalApp(modelData)

                            background: Rectangle {
                                radius: 7
                                color: lAppBtn.selected
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.18)
                                    : (lAppBtn.hovered ? Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.06) : "transparent")
                            }

                            contentItem: RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 9

                                Kirigami.Icon {
                                    Layout.preferredWidth: 20
                                    Layout.preferredHeight: 20
                                    source: lAppBtn.modelData.icon
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: lAppBtn.modelData.name
                                        textFormat: Text.PlainText
                                        font.weight: lAppBtn.selected ? Font.DemiBold : Font.Medium
                                        elide: Text.ElideRight
                                    }
                                    Controls.Label {
                                        font.pixelSize: 10
                                        color: Kirigami.Theme.disabledTextColor
                                        text: lAppBtn.modelData.isKdeNative
                                            ? i18n("Native KDE + Scoped")
                                            : i18n("App-Scoped")
                                    }
                                }

                                Controls.Label {
                                    text: String((lAppBtn.modelData.scopedCount || 0) + (lAppBtn.modelData.nativeOverridesCount || 0))
                                    font.pixelSize: 11
                                    color: lAppBtn.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                                }
                            }
                        }
                    }

                    Controls.Button {
                        Layout.fillWidth: true
                        text: i18n("Add for Any App…")
                        icon.name: "list-add"
                        onClicked: newShortcutDialog.openFresh(false, "", "", "")
                    }
                }
            }

            Rectangle {
                Layout.fillHeight: true
                implicitWidth: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.09)
            }

            // Right Pane: Selected App's Local & App-Scoped Shortcuts
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                Layout.topMargin: 16
                Layout.bottomMargin: 14
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    visible: root.activeLocalKey.length > 0
                    spacing: 12

                    Kirigami.Icon { Layout.preferredWidth: 24; Layout.preferredHeight: 24; source: root.activeLocalIcon }

                    Kirigami.Heading {
                        level: 3
                        text: root.activeLocalName
                        textFormat: Text.PlainText
                        font.weight: Font.DemiBold
                    }

                    Item { Layout.fillWidth: true }

                    Controls.Button {
                        text: i18n("Add Command for %1", root.activeLocalName)
                        icon.name: "list-add"
                        onClicked: newShortcutDialog.openFresh(
                            false, root.activeLocalDesktopId, root.activeLocalName, root.activeLocalIcon)
                    }

                    Kirigami.SearchField {
                        Layout.preferredWidth: 210
                        placeholderText: i18n("Filter in %1…", root.activeLocalName)
                        text: root.localSearchQuery
                        onTextChanged: {
                            root.localSearchQuery = text
                            root.refreshLocalLists()
                        }
                    }
                }

                Controls.ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: root.activeLocalKey.length > 0
                    clip: true
                    Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: parent.width - 10
                        spacing: 18

                        // Section 1: App-Scoped Command Shortcuts (works for ANY app!)
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Controls.Label {
                                text: i18n("APP-SCOPED COMMANDS (ACTIVE ONLY INSIDE %1)", root.activeLocalName.toUpperCase())
                                textFormat: Text.PlainText
                                font.pixelSize: 10
                                font.weight: Font.Bold
                                font.letterSpacing: 0.7
                                color: Kirigami.Theme.disabledTextColor
                            }

                            Controls.Label {
                                visible: root.currentScopedList.length === 0
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("No app-scoped commands yet for %1. Click \"Add Command\" above to run a command or script only while %1 is focused.", root.activeLocalName)
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }

                            Repeater {
                                model: root.currentScopedList
                                delegate: Item {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 52

                                    HoverHandler { id: scHover }

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 7
                                        color: scHover.hovered
                                            ? Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.045)
                                            : "transparent"
                                    }
                                    Rectangle {
                                        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                                        height: 1
                                        color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.06)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10; anchors.rightMargin: 8
                                        spacing: 12

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Controls.Label {
                                                text: modelData.name
                                                textFormat: Text.PlainText
                                                font.weight: Font.Medium
                                                font.pixelSize: 13
                                            }
                                            Controls.Label {
                                                text: "$ " + modelData.command
                                                textFormat: Text.PlainText
                                                font.family: "monospace"
                                                font.pixelSize: 11
                                                color: Kirigami.Theme.disabledTextColor
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }

                                        Controls.ToolButton {
                                            opacity: scHover.hovered ? 1.0 : 0.0
                                            icon.name: "edit-delete"
                                            implicitWidth: 28; implicitHeight: 28
                                            Controls.ToolTip.visible: hovered
                                            Controls.ToolTip.text: i18n("Delete shortcut")
                                            onClicked: root.controller.deleteAppScopedShortcut(modelData.id)
                                        }

                                        Controls.AbstractButton {
                                            id: scKeyButton
                                            implicitHeight: 30
                                            implicitWidth: Math.max(88, scKeyRow.implicitWidth + 14)
                                            rightPadding: 6
                                            onClicked: captureDialog.openForScoped(
                                                modelData.id, root.activeLocalName, modelData.name, modelData.keySequence)
                                            background: Rectangle {
                                                radius: 6
                                                color: scKeyButton.hovered
                                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.14)
                                                    : "transparent"
                                            }
                                            contentItem: RowLayout {
                                                id: scKeyRow
                                                spacing: 3

                                                Item { Layout.fillWidth: true }
                                                Repeater {
                                                    model: root.controller.keyParts(modelData.keySequence || "")
                                                    delegate: Rectangle {
                                                        required property string modelData
                                                        radius: 5
                                                        implicitHeight: 24
                                                        implicitWidth: sckLbl.implicitWidth + 14
                                                        color: Kirigami.Theme.alternateBackgroundColor
                                                        border.width: 1
                                                        border.color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.2)
                                                        Controls.Label {
                                                            id: sckLbl
                                                            anchors.centerIn: parent
                                                            text: modelData
                                                            font.family: "monospace"
                                                            font.pixelSize: 11
                                                            font.weight: Font.DemiBold
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Section 2: Native KDE In-App Shortcuts (zero interference with other apps!)
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: root.activeLocalKdeAppId.length > 0
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Controls.Label {
                                    text: i18n("NATIVE IN-APP SHORTCUTS (ONLY INSIDE %1)", root.activeLocalName.toUpperCase())
                                    textFormat: Text.PlainText
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    font.letterSpacing: 0.7
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Item { Layout.fillWidth: true }
                                Controls.CheckBox {
                                    text: i18n("Customized only")
                                    checked: root.localOverridesOnly
                                    onToggled: {
                                        root.localOverridesOnly = checked
                                        root.refreshLocalLists()
                                    }
                                }
                            }

                            Repeater {
                                model: root.currentNativeList
                                delegate: Item {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 46

                                    HoverHandler { id: natHover }

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 7
                                        color: natHover.hovered
                                            ? Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.045)
                                            : "transparent"
                                    }
                                    Rectangle {
                                        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                                        height: 1
                                        color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.06)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10; anchors.rightMargin: 8
                                        spacing: 12

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: modelData.actionName
                                            textFormat: Text.PlainText
                                            font.weight: modelData.hasOverride ? Font.DemiBold : Font.Normal
                                            font.pixelSize: 13
                                            elide: Text.ElideRight
                                        }

                                        Controls.ToolButton {
                                            visible: !!modelData.hasOverride
                                            opacity: natHover.hovered ? 1.0 : 0.0
                                            icon.name: "edit-undo"
                                            implicitWidth: 28; implicitHeight: 28
                                            Controls.ToolTip.visible: hovered
                                            Controls.ToolTip.text: i18n("Reset to app default")
                                            onClicked: {
                                                root.controller.setKXmlGuiShortcut(modelData.rcFilePath, modelData.actionId, "")
                                                root.refreshLocalLists()
                                            }
                                        }

                                        Controls.AbstractButton {
                                            id: natKeyButton
                                            implicitHeight: 30
                                            implicitWidth: Math.max(100, natKeyRow.implicitWidth + 14)
                                            rightPadding: 6
                                            onClicked: captureDialog.openForKXmlGui(
                                                root.activeLocalName, modelData.rcFilePath,
                                                modelData.actionId, modelData.actionName, modelData.shortcut)
                                            background: Rectangle {
                                                radius: 6
                                                color: natKeyButton.hovered
                                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.14)
                                                    : "transparent"
                                            }
                                            contentItem: RowLayout {
                                                id: natKeyRow
                                                spacing: 3

                                                Item { Layout.fillWidth: true }

                                                Controls.Label {
                                                    visible: !modelData.hasOverride
                                                    text: i18n("App default")
                                                    font.pixelSize: 12
                                                    color: natHover.hovered ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                                                }

                                                Repeater {
                                                    model: modelData.hasOverride ? root.controller.keyParts(modelData.shortcut || "") : []
                                                    delegate: Rectangle {
                                                        required property string modelData
                                                        radius: 5
                                                        implicitHeight: 24
                                                        implicitWidth: nkLbl.implicitWidth + 14
                                                        color: Kirigami.Theme.alternateBackgroundColor
                                                        border.width: 1
                                                        border.color: Kirigami.Theme.highlightColor
                                                        Controls.Label {
                                                            id: nkLbl
                                                            anchors.centerIn: parent
                                                            text: modelData
                                                            font.family: "monospace"
                                                            font.pixelSize: 11
                                                            font.weight: Font.DemiBold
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
                }

                Kirigami.PlaceholderMessage {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: root.activeLocalKey.length === 0
                    icon.name: "window-symbolic"
                    text: i18n("No app-specific shortcuts yet")
                    explanation: i18n("Click \"New Shortcut\" above and uncheck \"Global shortcut\" to bind a shortcut that only fires inside a chosen app.")
                }
            }
        }
    }
}
