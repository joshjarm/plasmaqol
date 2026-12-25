// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    required property var controller
    property var shortcutsController

    property string bannerText: ""
    property bool bannerIsError: false

    // Interactive recursive KWin tile tree currently loaded in the Snap Zone Designer
    property var tileTree: ({
        layoutDirection: "horizontal",
        tiles: [{ width: 0.25 }, { width: 0.50 }, { width: 0.25 }]
    })
    property var flatZones: []          // [{ index, path, x, y, width, height, parentDir, share }]
    property var flatDividers: []       // [{ parentPath, leftIdx, rightIdx, orientation, x, y, len, parentOrigin, parentSpan }]
    property int selectedZoneIndex: 0
    property string selectedMonitorName: "__all__"
    property real selectedMonitorAspect: 16.0 / 9.0
    property var zoneShortcuts: []      // parallel array indexed by flatZones index
    property string activeLayoutId: ""
    property string activeLayoutName: ""
    property bool applyToCurrentDesktopOnly: false
    /// KWin widens every tile below this fraction of the screen when it reads its settings at login.
    readonly property real minZoneSize: 0.15
    property bool designerDirty: false  // edited since it was last loaded, saved or applied
    property var quickTileHotkeys: []

    // Key capture state for either a snap zone or a KWin quick-tile action
    property bool capturingKey: false
    property string captureTargetKind: ""   // "zone" | "kwin"
    property int captureZoneIdx: -1
    property string captureKwinComp: ""
    property string captureKwinAction: ""
    property string captureKwinName: ""

    function cloneTree(obj) {
        return JSON.parse(JSON.stringify(obj))
    }

    function getNodeAtPath(tree, path) {
        var cur = tree
        for (var i = 0; i < path.length; ++i) {
            if (!cur.tiles || path[i] < 0 || path[i] >= cur.tiles.length) {
                return null
            }
            cur = cur.tiles[path[i]]
        }
        return cur
    }

    function rebuildFlatZones() {
        var out = []
        var divs = []
        function walk(node, path, rx, ry, rw, rh, parentDir, share) {
            if (!node.tiles || node.tiles.length === 0) {
                out.push({
                    index: out.length,
                    path: path.slice(),
                    x: rx,
                    y: ry,
                    width: rw,
                    height: rh,
                    parentDir: parentDir,
                    share: share
                })
                return
            }
            var dir = node.layoutDirection === "vertical" ? "vertical" : "horizontal"
            var n = node.tiles.length
            var fallback = 1.0 / n
            var offset = 0.0
            for (var i = 0; i < n; ++i) {
                var child = node.tiles[i]
                var s = dir === "vertical"
                    ? (child.height !== undefined ? child.height : fallback)
                    : (child.width !== undefined ? child.width : fallback)
                s = Math.max(0.05, Math.min(1.0, s))
                if (dir === "vertical") {
                    walk(child, path.concat([i]), rx, ry + offset * rh, rw, s * rh, dir, s)
                    offset += s
                    if (i < n - 1) {
                        divs.push({
                            parentPath: path.slice(),
                            leftIdx: i,
                            rightIdx: i + 1,
                            orientation: "horizontal",
                            x: rx,
                            y: ry + offset * rh,
                            len: rw,
                            parentOrigin: ry,
                            parentSpan: rh
                        })
                    }
                } else {
                    walk(child, path.concat([i]), rx + offset * rw, ry, s * rw, rh, dir, s)
                    offset += s
                    if (i < n - 1) {
                        divs.push({
                            parentPath: path.slice(),
                            leftIdx: i,
                            rightIdx: i + 1,
                            orientation: "vertical",
                            x: rx + offset * rw,
                            y: ry,
                            len: rh,
                            parentOrigin: rx,
                            parentSpan: rw
                        })
                    }
                }
            }
        }
        walk(tileTree, [], 0.0, 0.0, 1.0, 1.0, "horizontal", 1.0)
        flatZones = out
        flatDividers = divs
        if (selectedZoneIndex >= flatZones.length) {
            selectedZoneIndex = Math.max(0, flatZones.length - 1)
        }
        var sc = zoneShortcuts.slice()
        while (sc.length < flatZones.length) {
            sc.push("")
        }
        if (sc.length > flatZones.length) {
            sc = sc.slice(0, flatZones.length)
        }
        zoneShortcuts = sc
    }

    function selectMonitorTarget(outputName, aspect) {
        selectedMonitorName = outputName || "__all__"
        selectedMonitorAspect = (aspect && aspect > 0.5 && aspect < 4.5) ? aspect : (16.0 / 9.0)
        if (!controller) return
        // Show what is in effect there, but never throw away a design that hasn't been applied yet.
        var assigned = controller.monitorSnapLayout(selectedMonitorName)
        if (assigned.hasCustom || !designerDirty) {
            loadTilesJson(assigned.tilesJson, assigned.zoneShortcuts, "", "")
        }
    }

    function setZoneShortcut(zoneIndex, sequence) {
        // Only one zone can have a key, so it moves here from another one.
        var copy = zoneShortcuts.map(key => key === sequence ? "" : key)
        copy[zoneIndex] = sequence
        zoneShortcuts = copy
        designerDirty = true
    }

    function applyLayout(tilesJson, shortcuts) {
        var targetId = applyToCurrentDesktopOnly ? controller.currentDesktopId : ""
        if (controller.applyMonitorSnapLayout(selectedMonitorName, tilesJson, shortcuts, targetId)) {
            designerDirty = false
            return true
        }
        return false
    }

    /// Smallest size, as a fraction of the screen, that `node` can have along `key` ("width" or "height") while every
    /// zone in it keeps the minimum size.
    function minSizeOf(node, key) {
        if (!node.tiles || node.tiles.length === 0) return minZoneSize
        var along = (node.layoutDirection === "vertical" ? "height" : "width") === key
        return Math.max.apply(null, node.tiles.map(function(child) {
            return minSizeOf(child, key) / (along ? (child[key] || 1.0 / node.tiles.length) : 1.0)
        }))
    }

    function dragDividerToNormalizedPos(divInfo, normPos) {
        if (!divInfo || divInfo.parentSpan <= 0.01) return
        var next = cloneTree(tileTree)
        var parent = getNodeAtPath(next, divInfo.parentPath)
        if (!parent || !parent.tiles || divInfo.rightIdx >= parent.tiles.length) return
        var isVertSplit = (parent.layoutDirection === "vertical")
        var key = isVertSplit ? "height" : "width"
        var n = parent.tiles.length
        var fallback = 1.0 / n

        var beforeSum = 0.0
        for (var i = 0; i < divInfo.leftIdx; ++i) {
            beforeSum += (parent.tiles[i][key] !== undefined ? parent.tiles[i][key] : fallback)
        }
        var leftShare = parent.tiles[divInfo.leftIdx][key] !== undefined ? parent.tiles[divInfo.leftIdx][key] : fallback
        var rightShare = parent.tiles[divInfo.rightIdx][key] !== undefined ? parent.tiles[divInfo.rightIdx][key] : fallback
        var pairTotal = leftShare + rightShare

        var relPos = (normPos - divInfo.parentOrigin) / divInfo.parentSpan
        var newLeft = relPos - beforeSum
        var minLeft = minSizeOf(parent.tiles[divInfo.leftIdx], key) / divInfo.parentSpan
        var minRight = minSizeOf(parent.tiles[divInfo.rightIdx], key) / divInfo.parentSpan
        if (minLeft + minRight > pairTotal) return
        newLeft = Math.max(minLeft, Math.min(pairTotal - minRight, newLeft))
        var newRight = pairTotal - newLeft

        parent.tiles[divInfo.leftIdx][key] = Math.round(newLeft * 1000) / 1000
        parent.tiles[divInfo.rightIdx][key] = Math.round(newRight * 1000) / 1000
        tileTree = next
        designerDirty = true
        rebuildFlatZones()
    }

    function loadTilesJson(jsonStr, shortcutsList, layoutId, layoutName) {
        try {
            var parsed = JSON.parse(jsonStr)
            if (parsed && parsed.tiles && parsed.tiles.length > 0) {
                tileTree = parsed
                zoneShortcuts = shortcutsList ? shortcutsList.slice() : []
                activeLayoutId = layoutId || ""
                activeLayoutName = layoutName || ""
                selectedZoneIndex = 0
                designerDirty = false
                rebuildFlatZones()
            }
        } catch (e) {}
    }

    function splitSelectedZone(direction) {
        if (selectedZoneIndex < 0 || selectedZoneIndex >= flatZones.length) {
            return
        }
        if (flatZones.length >= 12) {
            bannerIsError = true
            bannerText = i18n("Maximum of 12 snap zones reached for a single layout.")
            return
        }
        var z = flatZones[selectedZoneIndex]
        if ((direction === "vertical" ? z.height : z.width) / 2 < minZoneSize - 0.001) {
            bannerIsError = true
            bannerText = i18n("This zone is too small to split: KWin keeps every zone at least 15% of the screen wide and high.")
            return
        }
        var next = cloneTree(tileTree)
        var node = getNodeAtPath(next, z.path)
        if (!node) {
            return
        }
        node.layoutDirection = direction
        if (direction === "vertical") {
            node.tiles = [{ height: 0.5 }, { height: 0.5 }]
        } else {
            node.tiles = [{ width: 0.5 }, { width: 0.5 }]
        }
        // The first half keeps the zone's hotkey; every later zone moves up by one.
        var keys = zoneShortcuts.slice()
        keys.splice(selectedZoneIndex + 1, 0, "")
        zoneShortcuts = keys
        tileTree = next
        designerDirty = true
        rebuildFlatZones()
    }

    function deleteSelectedZone() {
        if (flatZones.length <= 1 || selectedZoneIndex < 0 || selectedZoneIndex >= flatZones.length) {
            return
        }
        var z = flatZones[selectedZoneIndex]
        if (z.path.length === 0) {
            return
        }
        var next = cloneTree(tileTree)
        var parentPath = z.path.slice(0, z.path.length - 1)
        var childIdx = z.path[z.path.length - 1]
        var parent = getNodeAtPath(next, parentPath)
        if (!parent || !parent.tiles || parent.tiles.length <= 1) {
            return
        }
        var dir = parent.layoutDirection === "vertical" ? "vertical" : "horizontal"
        var key = dir === "vertical" ? "height" : "width"
        parent.tiles.splice(childIdx, 1)

        if (parent.tiles.length === 1 && parentPath.length > 0) {
            // Collapse redundant single-child container into its sole remaining child
            var sole = parent.tiles[0]
            delete parent.layoutDirection
            delete parent.tiles
            if (sole.layoutDirection) {
                parent.layoutDirection = sole.layoutDirection
            }
            if (sole.tiles) {
                parent.tiles = sole.tiles
            }
        } else {
            // Normalize remaining sibling shares to sum to 1.0
            var total = 0.0
            for (var i = 0; i < parent.tiles.length; ++i) {
                total += (parent.tiles[i][key] || (1.0 / parent.tiles.length))
            }
            for (var j = 0; j < parent.tiles.length; ++j) {
                var raw = parent.tiles[j][key] || (1.0 / parent.tiles.length)
                parent.tiles[j][key] = Math.round((raw / total) * 1000) / 1000
            }
        }
        var keys = zoneShortcuts.slice()
        keys.splice(selectedZoneIndex, 1)
        zoneShortcuts = keys
        tileTree = next
        designerDirty = true
        rebuildFlatZones()
    }

    function resizeSelectedZoneShare(newPercent) {
        if (selectedZoneIndex < 0 || selectedZoneIndex >= flatZones.length) {
            return
        }
        var z = flatZones[selectedZoneIndex]
        if (z.path.length === 0) {
            return
        }
        var next = cloneTree(tileTree)
        var parentPath = z.path.slice(0, z.path.length - 1)
        var childIdx = z.path[z.path.length - 1]
        var parent = getNodeAtPath(next, parentPath)
        if (!parent || !parent.tiles || parent.tiles.length < 2) {
            return
        }
        var dir = parent.layoutDirection === "vertical" ? "vertical" : "horizontal"
        var key = dir === "vertical" ? "height" : "width"
        var parentSpan = z[key] / z.share
        var otherTotal = 0.0
        for (var i = 0; i < parent.tiles.length; ++i) {
            if (i !== childIdx) {
                otherTotal += (parent.tiles[i][key] || (1.0 / parent.tiles.length))
            }
        }
        // The other zones shrink in proportion, so the tightest one sets the limit.
        var minRemaining = 0.0
        for (var k = 0; k < parent.tiles.length; ++k) {
            if (k !== childIdx) {
                var share = parent.tiles[k][key] || (1.0 / parent.tiles.length)
                minRemaining = Math.max(minRemaining, minSizeOf(parent.tiles[k], key) / parentSpan * otherTotal / share)
            }
        }
        var minTarget = minZoneSize / parentSpan
        if (minTarget + minRemaining > 1.0) {
            rebuildFlatZones() // moves the slider back
            return
        }
        var target = Math.max(minTarget, Math.min(1.0 - minRemaining, newPercent / 100.0))
        var remaining = 1.0 - target
        for (var j = 0; j < parent.tiles.length; ++j) {
            if (j === childIdx) {
                parent.tiles[j][key] = Math.round(target * 1000) / 1000
            } else {
                var oldShare = parent.tiles[j][key] || (1.0 / parent.tiles.length)
                var ratio = otherTotal > 0 ? (oldShare / otherTotal) : (1.0 / (parent.tiles.length - 1))
                parent.tiles[j][key] = Math.round((remaining * ratio) * 1000) / 1000
            }
        }
        tileTree = next
        designerDirty = true
        rebuildFlatZones()
    }

    function reloadQuickTileHotkeys() {
        if (!shortcutsController) {
            quickTileHotkeys = []
            return
        }
        quickTileHotkeys = shortcutsController.kwinActionsMatching([
            "Window Quick Tile Left",
            "Window Quick Tile Right",
            "Window Quick Tile Top",
            "Window Quick Tile Bottom",
            "Window Quick Tile Top Left",
            "Window Quick Tile Top Right",
            "Window Quick Tile Bottom Left",
            "Window Quick Tile Bottom Right",
            "Window Maximize",
            "Edit Tiles"
        ])
    }

    Component.onCompleted: {
        rebuildFlatZones()
        selectMonitorTarget("__all__", selectedMonitorAspect)
        reloadQuickTileHotkeys()
    }

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerText = message
            root.bannerIsError = isError
        }
    }

    Connections {
        target: root.shortcutsController
        function onCountsChanged() {
            root.reloadQuickTileHotkeys()
        }
    }

    // Live keyboard capture dialog for Snap Zone or KWin Quick-Tile shortcuts
    Controls.Dialog {
        id: hotkeyCaptureDialog
        title: root.captureTargetKind === "zone"
            ? i18n("Record Hotkey for Snap Zone %1", root.captureZoneIdx + 1)
            : i18n("Record Hotkey for %1", root.captureKwinName)
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: 420
        standardButtons: Controls.Dialog.Cancel

        onOpened: captureFocusBox.forceActiveFocus()
        onClosed: root.capturingKey = false

        contentItem: ColumnLayout {
            spacing: 12

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: i18n("Press any key combination now (e.g. Meta+Ctrl+1, Meta+Left, Ctrl+Alt+T). Press Escape to cancel.")
            }

            Rectangle {
                id: captureFocusBox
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
                        hotkeyCaptureDialog.close()
                        event.accepted = true
                        return
                    }
                    var seq = root.controller.formatKeyEvent(event.key, event.modifiers)
                    if (seq && seq.length > 0) {
                        if (root.captureTargetKind === "zone") {
                            root.setZoneShortcut(root.captureZoneIdx, seq)
                        } else if (root.captureTargetKind === "kwin" && root.shortcutsController) {
                            root.shortcutsController.setShortcut(root.captureKwinComp, root.captureKwinAction, [seq])
                        }
                        hotkeyCaptureDialog.close()
                        event.accepted = true
                    }
                }
            }
        }
    }

    Controls.Dialog {
        id: saveLayoutDialog
        property string layoutNameInput: ""
        title: i18n("Save Custom Snap Zone Layout")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: 400
        standardButtons: Controls.Dialog.Cancel | Controls.Dialog.Ok

        contentItem: ColumnLayout {
            spacing: 8
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: i18n("Give this custom snap zone layout a name so you can reuse or switch to it anytime:")
            }
            Controls.TextField {
                Layout.fillWidth: true
                placeholderText: i18n("e.g. Ultrawide Coding 3-Zone, Stream Layout")
                text: saveLayoutDialog.layoutNameInput
                onTextEdited: saveLayoutDialog.layoutNameInput = text
            }
        }

        onAccepted: {
            if (root.controller.saveCustomSnapLayout(root.activeLayoutId, layoutNameInput,
                                                     JSON.stringify(root.tileTree), root.zoneShortcuts)) {
                root.activeLayoutName = layoutNameInput.trim()
                var saved = root.controller.customSnapLayouts.find(
                    layout => layout.name === root.activeLayoutName)
                root.activeLayoutId = saved ? saved.id : ""
                root.designerDirty = false
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            Layout.bottomMargin: 12
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Quick Tiling & Snap Zones")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("Create custom Plasma 6 snap zones, adjust gaps, and bind quick-tile & snap-to-zone hotkeys")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.Button {
                text: i18n("Save Layout…")
                icon.name: "document-save"
                onClicked: {
                    saveLayoutDialog.layoutNameInput = root.activeLayoutName
                    saveLayoutDialog.open()
                }
            }

            Controls.Button {
                text: root.selectedMonitorName === "__all__"
                    ? i18n("Apply to KWin")
                    : i18n("Apply to %1", root.selectedMonitorName)
                icon.name: "dialog-ok-apply"
                highlighted: true
                onClicked: root.applyLayout(JSON.stringify(root.tileTree), root.zoneShortcuts)
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: visible ? 10 : 0
            visible: root.bannerText.length > 0
            text: root.bannerText
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Positive
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) {
                    root.bannerText = ""
                }
            }
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: 16
                Layout.bottomMargin: 24

                // ===== SECTION 0: EASY SNAP (DRAG WITHOUT SHIFT) =====
                Rectangle {
                    id: easySnapCard
                    readonly property string currentMode:
                        (root.controller && root.controller.viewportSettings && root.controller.viewportSettings.easySnapMode)
                            ? root.controller.viewportSettings.easySnapMode
                            : "off"
                    readonly property bool electricTiling:
                        (root.controller && root.controller.viewportSettings && root.controller.viewportSettings.electricBorderTiling !== undefined)
                            ? root.controller.viewportSettings.electricBorderTiling
                            : true

                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: easySnapCol.implicitHeight + 32
                    radius: 8
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: easySnapCard.currentMode !== "off"
                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                  Kirigami.Theme.highlightColor.g,
                                  Kirigami.Theme.highlightColor.b, 0.45)
                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: easySnapCol
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Kirigami.Heading {
                                    level: 3
                                    text: i18n("Easy Snap — Drag to Snap Without Holding Shift")
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                    text: i18n("Stock Plasma 6 requires holding Shift to drop into custom tile zones. Pick an Easy Snap mode below to snap into your custom zones just by dragging.")
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Repeater {
                                model: [
                                    {
                                        id: "off",
                                        title: i18n("Off (Shift+Drag)"),
                                        desc: i18n("Classic KWin behavior — hold Shift while dragging to use custom zones"),
                                        icon: "input-keyboard"
                                    },
                                    {
                                        id: "top-bar",
                                        title: i18n("Top-Edge Snap Bar"),
                                        desc: i18n("Drag a window to the top edge to reveal your zone bar — drop to snap (Windows 11 style)"),
                                        icon: "align-vertical-top"
                                    },
                                    {
                                        id: "overlay",
                                        title: i18n("Full-Screen Overlay"),
                                        desc: i18n("Show translucent snap zones across the screen whenever you drag any window"),
                                        icon: "view-grid-symbolic"
                                    }
                                ]
                                delegate: Controls.AbstractButton {
                                    id: snapModeBtn
                                    required property var modelData
                                    readonly property bool selected: easySnapCard.currentMode === modelData.id

                                    Layout.fillWidth: true
                                    implicitHeight: 74
                                    onClicked: root.controller.applyEasySnap(
                                        modelData.id, easySnapCard.electricTiling, JSON.stringify(root.tileTree))

                                    background: Rectangle {
                                        radius: 8
                                        color: snapModeBtn.selected
                                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                      Kirigami.Theme.highlightColor.g,
                                                      Kirigami.Theme.highlightColor.b, 0.16)
                                            : (snapModeBtn.hovered
                                                ? Qt.rgba(Kirigami.Theme.textColor.r,
                                                          Kirigami.Theme.textColor.g,
                                                          Kirigami.Theme.textColor.b, 0.06)
                                                : Kirigami.Theme.backgroundColor)
                                        border.width: snapModeBtn.selected ? 2 : 1
                                        border.color: snapModeBtn.selected
                                            ? Kirigami.Theme.highlightColor
                                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.14)
                                    }

                                    contentItem: RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 10

                                        Kirigami.Icon {
                                            Layout.preferredWidth: 22
                                            Layout.preferredHeight: 22
                                            source: snapModeBtn.modelData.icon
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Controls.Label {
                                                text: snapModeBtn.modelData.title
                                                textFormat: Text.PlainText
                                                font.weight: Font.DemiBold
                                                font.pixelSize: 13
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                            }
                                            Controls.Label {
                                                text: snapModeBtn.modelData.desc
                                                font.pixelSize: 11
                                                color: Kirigami.Theme.disabledTextColor
                                                wrapMode: Text.WordWrap
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Controls.CheckBox {
                                text: i18n("Also keep Plasma's built-in Screen-Edge Half & Quarter Snap (drag to left/right edges or corners)")
                                checked: easySnapCard.electricTiling
                                onToggled: root.controller.applyEasySnap(
                                    easySnapCard.currentMode, checked, JSON.stringify(root.tileTree))
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }
                }

                // ===== SECTION 1: INTERACTIVE VISUAL SNAP ZONE CREATOR =====
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: designerCol.implicitHeight + 32
                    radius: 8
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: designerCol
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
                                    text: i18n("Interactive Snap Zone Designer")
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                    text: i18n("Click any zone to split or delete it, or drag the borders between zones directly on the canvas to resize them.")
                                }
                            }

                            Controls.CheckBox {
                                text: i18n("Current desktop only")
                                checked: root.applyToCurrentDesktopOnly
                                onToggled: root.applyToCurrentDesktopOnly = checked
                            }
                        }

                        // Multi-Monitor Target Bar (auto-shown when 2 or more monitors are connected!)
                        Rectangle {
                            visible: root.controller && (root.controller.monitors || []).length >= 2
                            Layout.fillWidth: true
                            implicitHeight: monBarRow.implicitHeight + 16
                            radius: 8
                            color: Kirigami.Theme.backgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.35)

                            Flow {
                                id: monBarRow
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 8

                                RowLayout {
                                    spacing: 6
                                    Kirigami.Icon {
                                        Layout.preferredWidth: 18
                                        Layout.preferredHeight: 18
                                        source: "video-display"
                                    }
                                    Controls.Label {
                                        text: i18n("Monitor:")
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 12
                                    }
                                }

                                Controls.Button {
                                    checkable: true
                                    checked: root.selectedMonitorName === "__all__"
                                    text: i18n("All Monitors (Shared)")
                                    onClicked: root.selectMonitorTarget("__all__", 16.0 / 9.0)
                                }

                                Repeater {
                                    model: root.controller ? (root.controller.monitors || []) : []
                                    delegate: Controls.Button {
                                        required property var modelData
                                        checkable: true
                                        checked: root.selectedMonitorName === modelData.name
                                        text: (modelData.hasCustomLayout ? "● " : "")
                                            + modelData.name + " (" + modelData.resolution + ")"
                                            + (modelData.isPrimary ? " ★" : "")
                                        onClicked: root.selectMonitorTarget(
                                            modelData.name,
                                            modelData.height > 0 ? (modelData.width / modelData.height) : (16.0 / 9.0))
                                    }
                                }
                            }
                        }

                        // Designer toolbar for the currently selected zone
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Controls.Button {
                                text: i18n("Split Left / Right")
                                icon.name: "view-split-left-right"
                                onClicked: root.splitSelectedZone("horizontal")
                            }

                            Controls.Button {
                                text: i18n("Split Top / Bottom")
                                icon.name: "view-split-top-bottom"
                                onClicked: root.splitSelectedZone("vertical")
                            }

                            Controls.Button {
                                text: i18n("Delete Zone")
                                icon.name: "edit-delete"
                                enabled: root.flatZones.length > 1
                                onClicked: root.deleteSelectedZone()
                            }

                            Controls.Button {
                                text: i18n("Reset")
                                icon.name: "edit-undo"
                                onClicked: {
                                    root.tileTree = { layoutDirection: "horizontal", tiles: [{ width: 0.5 }, { width: 0.5 }] }
                                    root.zoneShortcuts = []
                                    root.activeLayoutId = ""
                                    root.activeLayoutName = ""
                                    root.selectedZoneIndex = 0
                                    root.designerDirty = true
                                    root.rebuildFlatZones()
                                }
                            }

                            Item { Layout.fillWidth: true }

                            Controls.Label {
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("Zone %1 size:", root.selectedZoneIndex + 1)
                                visible: root.flatZones.length > 1
                            }

                            Controls.Slider {
                                Layout.preferredWidth: 140
                                visible: root.flatZones.length > 1
                                from: 15
                                to: 85
                                stepSize: 5
                                value: (root.selectedZoneIndex >= 0 && root.selectedZoneIndex < root.flatZones.length)
                                    ? Math.round(root.flatZones[root.selectedZoneIndex].share * 100)
                                    : 50
                                onMoved: root.resizeSelectedZoneShare(Math.round(value))
                            }

                            Controls.Label {
                                visible: root.flatZones.length > 1
                                font.weight: Font.Medium
                                Layout.preferredWidth: 38
                                text: ((root.selectedZoneIndex >= 0 && root.selectedZoneIndex < root.flatZones.length)
                                    ? Math.round(root.flatZones[root.selectedZoneIndex].share * 100)
                                    : 50) + "%"
                            }
                        }

                        // Live Monitor Canvas (matches selected monitor's real aspect ratio!)
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 740
                            Layout.alignment: Qt.AlignHCenter
                            implicitHeight: Math.max(200, Math.min(440, Math.round(Math.min(width > 0 ? width : 640, 740) / root.selectedMonitorAspect)))
                            radius: 10
                            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.25)
                            border.width: 2
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.22)

                            Item {
                                id: innerArea
                                anchors.fill: parent
                                anchors.margins: 10

                                Repeater {
                                    model: root.flatZones
                                    delegate: Rectangle {
                                        required property var modelData
                                        readonly property bool isSel: modelData.index === root.selectedZoneIndex
                                        readonly property int padPx: Math.max(3, Math.round(root.controller.tilePadding / 2))

                                        x: Math.round(modelData.x * innerArea.width) + padPx
                                        y: Math.round(modelData.y * innerArea.height) + padPx
                                        width: Math.max(24, Math.round(modelData.width * innerArea.width) - padPx * 2)
                                        height: Math.max(24, Math.round(modelData.height * innerArea.height) - padPx * 2)
                                        radius: 6
                                        color: isSel
                                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                      Kirigami.Theme.highlightColor.g,
                                                      Kirigami.Theme.highlightColor.b, 0.28)
                                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.10)
                                        border.width: isSel ? 2 : 1
                                        border.color: isSel
                                            ? Kirigami.Theme.highlightColor
                                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.25)

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.selectedZoneIndex = modelData.index
                                        }

                                        ColumnLayout {
                                            anchors.centerIn: parent
                                            spacing: 3

                                            Controls.Label {
                                                Layout.alignment: Qt.AlignHCenter
                                                font.weight: Font.DemiBold
                                                font.pixelSize: 14
                                                text: i18n("Zone %1", modelData.index + 1)
                                            }

                                            Controls.Label {
                                                Layout.alignment: Qt.AlignHCenter
                                                font.pixelSize: 11
                                                color: Kirigami.Theme.disabledTextColor
                                                text: Math.round(modelData.width * 100) + "% × " + Math.round(modelData.height * 100) + "%"
                                            }

                                            Rectangle {
                                                Layout.alignment: Qt.AlignHCenter
                                                visible: (root.zoneShortcuts[modelData.index] || "").length > 0
                                                radius: 4
                                                implicitHeight: 20
                                                implicitWidth: zKeyLbl.implicitWidth + 10
                                                color: Kirigami.Theme.highlightColor

                                                Controls.Label {
                                                    id: zKeyLbl
                                                    anchors.centerIn: parent
                                                    font.family: "monospace"
                                                    font.pixelSize: 10
                                                    color: Kirigami.Theme.highlightedTextColor
                                                    text: root.zoneShortcuts[modelData.index] || ""
                                                }
                                            }
                                        }
                                    }
                                }

                                // Interactive Drag-to-Resize Divider Handles between adjacent zones!
                                Repeater {
                                    model: root.flatDividers.length
                                    delegate: Item {
                                        id: divHandle
                                        required property int index
                                        readonly property var d: root.flatDividers[index] || ({ orientation: "vertical", x: 0.5, y: 0, len: 1 })
                                        readonly property bool isVert: d.orientation === "vertical"

                                        z: 25
                                        x: isVert ? Math.round(d.x * innerArea.width) - 7 : Math.round(d.x * innerArea.width) + 6
                                        y: isVert ? Math.round(d.y * innerArea.height) + 6 : Math.round(d.y * innerArea.height) - 7
                                        width: isVert ? 14 : Math.max(16, Math.round(d.len * innerArea.width) - 12)
                                        height: isVert ? Math.max(16, Math.round(d.len * innerArea.height) - 12) : 14

                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: divHandle.isVert ? (divMouse.containsMouse || divMouse.pressed ? 6 : 4) : Math.min(54, parent.width * 0.55)
                                            height: divHandle.isVert ? Math.min(54, parent.height * 0.55) : (divMouse.containsMouse || divMouse.pressed ? 6 : 4)
                                            radius: 3
                                            color: (divMouse.containsMouse || divMouse.pressed)
                                                ? Kirigami.Theme.highlightColor
                                                : Qt.rgba(Kirigami.Theme.textColor.r,
                                                          Kirigami.Theme.textColor.g,
                                                          Kirigami.Theme.textColor.b, 0.42)
                                        }

                                        MouseArea {
                                            id: divMouse
                                            anchors.fill: parent
                                            preventStealing: true
                                            hoverEnabled: true
                                            cursorShape: divHandle.isVert ? Qt.SplitHCursor : Qt.SplitVCursor
                                            Controls.ToolTip.visible: containsMouse && !pressed
                                            Controls.ToolTip.text: i18n("Drag to resize adjacent zones")

                                            onPositionChanged: function(mouse) {
                                                if (!pressed) return
                                                var pt = mapToItem(innerArea, mouse.x, mouse.y)
                                                if (divHandle.isVert && innerArea.width > 0) {
                                                    root.dragDividerToNormalizedPos(divHandle.d, pt.x / innerArea.width)
                                                } else if (!divHandle.isVert && innerArea.height > 0) {
                                                    root.dragDividerToNormalizedPos(divHandle.d, pt.y / innerArea.height)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Tile Padding + Per-Zone Hotkey Bindings
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Controls.Label {
                                text: i18n("Snap Zone Gap / Padding:")
                                font.weight: Font.Medium
                            }

                            Controls.Slider {
                                id: paddingSlider
                                Layout.fillWidth: true
                                from: 0
                                to: 24
                                stepSize: 2
                                value: root.controller.tilePadding
                                onMoved: paddingTimer.restart()

                                // Each change rewrites KWin's settings, so wait until the slider settles.
                                Timer {
                                    id: paddingTimer
                                    interval: 300
                                    onTriggered: root.controller.setTilePadding(Math.round(paddingSlider.value))
                                }
                            }

                            Controls.Label {
                                Layout.preferredWidth: 42
                                horizontalAlignment: Text.AlignRight
                                font.weight: Font.Medium
                                text: Math.round(paddingSlider.value) + " px"
                            }
                        }

                        // Zone-to-Hotkey list
                        GridLayout {
                            Layout.fillWidth: true
                            columns: Math.max(1, Math.min(3, root.flatZones.length))
                            columnSpacing: 8
                            rowSpacing: 8

                            Repeater {
                                model: root.flatZones
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: zhkRow.implicitHeight + 12
                                    radius: 6
                                    color: Kirigami.Theme.backgroundColor
                                    border.width: 1
                                    border.color: modelData.index === root.selectedZoneIndex
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                                    RowLayout {
                                        id: zhkRow
                                        anchors.fill: parent
                                        anchors.margins: 6
                                        spacing: 6

                                        Controls.Label {
                                            font.weight: Font.Medium
                                            text: i18n("Zone %1:", modelData.index + 1)
                                        }

                                        Controls.Button {
                                            Layout.fillWidth: true
                                            text: (root.zoneShortcuts[modelData.index] || "").length > 0
                                                ? root.zoneShortcuts[modelData.index]
                                                : i18n("Bind Hotkey…")
                                            onClicked: {
                                                root.captureTargetKind = "zone"
                                                root.captureZoneIdx = modelData.index
                                                root.capturingKey = true
                                                hotkeyCaptureDialog.open()
                                            }
                                        }

                                        Controls.ToolButton {
                                            visible: (root.zoneShortcuts[modelData.index] || "").length > 0
                                            icon.name: "edit-clear"
                                            onClicked: {
                                                root.setZoneShortcut(modelData.index, "")
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ===== SECTION 2: STARTER PRESETS & SAVED CUSTOM SNAP LAYOUTS =====
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: presetsCol.implicitHeight + 32
                    radius: 8
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: presetsCol
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 12

                        Controls.Label {
                            text: i18n("Starter Templates & Saved Snap Zone Layouts")
                            font.weight: Font.DemiBold
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 8

                            Repeater {
                                model: root.controller.tilingPresets
                                delegate: Controls.Button {
                                    required property var modelData
                                    text: modelData.name
                                    icon.name: "view-grid-symbolic"
                                    onClicked: {
                                        var json = root.controller.tilesJsonForPreset(modelData.id)
                                        if (json.length > 0) {
                                            root.loadTilesJson(json, [], "", modelData.name)
                                            root.designerDirty = true
                                        }
                                    }
                                }
                            }
                        }

                        Repeater {
                            model: root.controller.customSnapLayouts
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: savedRow.implicitHeight + 14
                                radius: 6
                                color: Kirigami.Theme.backgroundColor
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.12)

                                RowLayout {
                                    id: savedRow
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 10

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Controls.Label {
                                            font.weight: Font.Medium
                                            text: modelData.name
                                            textFormat: Text.PlainText
                                        }
                                        Controls.Label {
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            text: i18np("1 snap zone", "%1 snap zones", modelData.zoneCount)
                                        }
                                    }

                                    Controls.Button {
                                        text: i18n("Edit")
                                        icon.name: "document-edit"
                                        onClicked: root.loadTilesJson(modelData.tilesJson, modelData.zoneShortcuts,
                                                                      modelData.id, modelData.name)
                                    }

                                    Controls.Button {
                                        text: i18n("Apply")
                                        icon.name: "dialog-ok-apply"
                                        onClicked: {
                                            if (root.applyLayout(modelData.tilesJson, modelData.zoneShortcuts)) {
                                                root.loadTilesJson(modelData.tilesJson, modelData.zoneShortcuts,
                                                                   modelData.id, modelData.name)
                                            }
                                        }
                                    }

                                    Controls.ToolButton {
                                        icon.name: "edit-delete"
                                        onClicked: root.controller.deleteCustomSnapLayout(modelData.id)
                                    }
                                }
                            }
                        }
                    }
                }

                // ===== SECTION 3: KWIN QUICK-TILING HOTKEYS =====
                Rectangle {
                    visible: root.quickTileHotkeys.length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: qthCol.implicitHeight + 32
                    radius: 8
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: qthCol
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 10

                        Controls.Label {
                            text: i18n("KWin Quick-Tiling Hotkeys")
                            font.weight: Font.DemiBold
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 12
                            rowSpacing: 8

                            Repeater {
                                model: root.quickTileHotkeys
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: hkRow.implicitHeight + 12
                                    radius: 6
                                    color: Kirigami.Theme.backgroundColor
                                    border.width: 1
                                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                          Kirigami.Theme.textColor.g,
                                                          Kirigami.Theme.textColor.b, 0.1)

                                    RowLayout {
                                        id: hkRow
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 8

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            text: modelData.actionName
                                            textFormat: Text.PlainText
                                        }

                                        Controls.Button {
                                            text: modelData.displayKeys
                                            onClicked: {
                                                root.captureTargetKind = "kwin"
                                                root.captureKwinComp = modelData.componentId
                                                root.captureKwinAction = modelData.actionId
                                                root.captureKwinName = modelData.actionName
                                                root.capturingKey = true
                                                hotkeyCaptureDialog.open()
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
}
