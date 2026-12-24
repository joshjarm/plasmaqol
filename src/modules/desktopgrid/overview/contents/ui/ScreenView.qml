// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWinComponents
import org.kde.plasma.components as PC3
import "../code/layout.js" as Layout

/// The overview on one monitor.
FocusScope {
    id: root

    readonly property QtObject targetScreen: KWinComponents.SceneView.screen
    readonly property var settings: effect.configuration
    property QtObject currentDesktop: KWinComponents.Workspace.currentDesktopForScreen(targetScreen)

    // All monitors, the main one first, and the desktop each of them shows
    readonly property var monitors: KWinComponents.Workspace.screenOrder
    property var shownDesktops: []
    /// Whether every monitor has a desktop of its own
    readonly property bool perMonitor: KWinComponents.Options.perOutputVirtualDesktops && monitors.length > 1
    /// Whether the windows of the other monitors are listed here as well
    readonly property bool listsAll: settings.AllMonitors && monitors.length > 1 && targetScreen === monitors[0]

    readonly property bool searchable: settings.ShowSearch
    readonly property string query: searchable ? searchField.text.trim() : ""

    // Result of the last relayout()
    property var rects: ({})
    property var frames: []
    property var order: [] // window ids in reading order
    property string selectedId: ""

    // The desktop that a dragged window would move to
    property QtObject dropDesktop: null

    // 0 = the plain desktop, 1 = the overview
    property real progress: 0

    focus: true
    Kirigami.Theme.inherit: false
    Kirigami.Theme.colorSet: Kirigami.Theme.Complementary

    Behavior on progress {
        NumberAnimation {
            duration: effect.animationDuration
            easing.type: Easing.OutCubic
        }
    }

    Component.onCompleted: {
        ++effect.viewsCreated;
        readDesktops();
        relayout();
        progress = 1;
        keyTarget.forceActiveFocus();
    }

    Connections {
        target: effect
        function onActivatedChanged() {
            root.progress = effect.activated ? 1 : 0;
            if (effect.activated) {
                searchField.clear();
                root.relayout();
                root.keyTarget.forceActiveFocus();
            }
        }
    }

    Connections {
        target: KWinComponents.Workspace
        function onCurrentDesktopChanged() {
            root.readDesktops();
            root.scheduleRelayout();
        }
        function onDesktopsChanged() {
            root.scheduleRelayout();
        }
        function onCurrentActivityChanged() {
            root.scheduleRelayout();
        }
    }

    onMonitorsChanged: {
        readDesktops();
        scheduleRelayout();
    }
    onListsAllChanged: scheduleRelayout()

    readonly property Item keyTarget: searchable ? searchField : root

    function windowId(window) {
        return String(window.internalId);
    }

    function readDesktops() {
        currentDesktop = KWinComponents.Workspace.currentDesktopForScreen(targetScreen);
        const shown = [];
        for (let i = 0; i < monitors.length; ++i) {
            shown.push(KWinComponents.Workspace.currentDesktopForScreen(monitors[i]));
        }
        shownDesktops = shown;
    }

    function monitorNumber(monitor) {
        return monitors.indexOf(monitor) + 1;
    }

    /// The desktop that is showing where the window is.
    function shownDesktop(window) {
        return window.output === targetScreen ? currentDesktop : shownDesktops[monitors.indexOf(window.output)] ?? currentDesktop;
    }

    /// The desktop a window is listed under.
    function homeDesktop(window) {
        const on = window.desktops;
        const shown = shownDesktop(window);
        return on.length === 0 || on.indexOf(shown) !== -1 ? shown : on[0];
    }

    function isListed(window) {
        return !window.deleted && !window.specialWindow && !window.skipSwitcher
            && (listsAll || window.output === targetScreen)
            && (window.activities.length === 0
                || window.activities.indexOf(KWinComponents.Workspace.currentActivity) !== -1)
            && !(settings.IgnoreMinimized && window.minimized)
            && (settings.Scope !== "current" || homeDesktop(window) === shownDesktop(window));
    }

    function appName(window) {
        return Layout.appName(window.desktopFileName || window.resourceClass, window.caption);
    }

    function matchesSearch(window) {
        return query === "" || Layout.matches(window.caption + " " + appName(window), query);
    }

    function desktopTitle(position) {
        return i18ndc("plasmaqol", "Desktop number and name", "%1  %2", position + 1,
                      KWinComponents.Workspace.desktops[position]?.name ?? "");
    }

    /// Follow a window that is being dragged. Its own group is no target, so letting go there changes nothing.
    function dragOver(window, scenePosition) {
        const point = mapFromItem(null, scenePosition);
        const frame = frames.find(item => item.desktop && item.desktop !== homeDesktop(window)
            && point.x >= item.x && point.x < item.x + item.width
            && point.y >= item.y && point.y < item.y + item.height);
        dropDesktop = desktopBar.desktopAt(scenePosition) ?? frame?.desktop ?? null;
    }

    function drop(window) {
        if (dropDesktop && effect.activated) {
            window.desktops = [dropDesktop];
        }
        dropDesktop = null;
    }

    function scheduleRelayout() {
        Qt.callLater(relayout);
    }

    function relayout() {
        const desktops = KWinComponents.Workspace.desktops;
        const byApp = settings.GroupBy === "app";
        const groups = new Map();
        if (!byApp && settings.Scope !== "current") {
            // Empty desktops are listed too, so that windows can be dropped on them.
            for (let i = 0; i < desktops.length; ++i) {
                groups.set(i, { key: i, name: desktopTitle(i), windows: [] });
            }
        }
        const listed = [];
        for (let i = 0; i < tiles.count; ++i) {
            const window = tiles.itemAt(i)?.window;
            if (window && isListed(window)) {
                listed.push(window);
            }
        }
        // This monitor's windows come first in every group.
        const own = listed.filter(window => window.output === targetScreen);
        for (const window of own.concat(listed.filter(window => window.output !== targetScreen))) {
            const app = appName(window);
            const position = desktops.indexOf(homeDesktop(window));
            const key = byApp ? app.toLowerCase() : position;
            if (!groups.has(key)) {
                groups.set(key, { key: key, name: byApp ? app : desktopTitle(position), windows: [] });
            }
            groups.get(key).windows.push({ id: windowId(window), width: window.width, height: window.height });
        }

        const sorted = [...groups.values()].sort((a, b) => byApp ? a.key.localeCompare(b.key) : a.key - b.key);
        const placed = Layout.placeGroups(sorted, {
            x: windowArea.x, y: windowArea.y, width: windowArea.width, height: windowArea.height
        }, {
            gap: settings.Gap,
            padding: Kirigami.Units.largeSpacing * 2,
            headerHeight: headerMetrics.height + Kirigami.Units.largeSpacing * 3,
            labelHeight: settings.ShowTitles ? headerMetrics.height + Kirigami.Units.smallSpacing * 2 : 0,
            emptyWidth: Kirigami.Units.gridUnit * 10
        });
        rects = placed.rects;
        frames = placed.frames.map(frame => Object.assign(frame, {
            name: groups.get(frame.key).name,
            desktop: byApp ? null : desktops[frame.key]
        }));
        const ids = [];
        for (const group of sorted) {
            group.windows.forEach(window => ids.push(window.id));
        }
        order = ids;
        if (order.indexOf(selectedId) === -1) {
            selectedId = "";
        }
    }

    function tileFor(id) {
        for (let i = 0; i < tiles.count; ++i) {
            const tile = tiles.itemAt(i);
            if (tile && windowId(tile.window) === id) {
                return tile;
            }
        }
        return null;
    }

    function matchingIds() {
        return order.filter(id => {
            const tile = tileFor(id);
            return tile && matchesSearch(tile.window);
        });
    }

    function open(id) {
        const tile = tileFor(id);
        if (tile) {
            KWinComponents.Workspace.activeWindow = tile.window;
            effect.deactivate();
        }
    }

    function switchTo(desktop) {
        if (desktop === currentDesktop) {
            effect.deactivate();
        } else {
            KWinComponents.Workspace.setCurrentDesktopForScreen(desktop, targetScreen);
        }
    }

    function showOnMonitor(monitor, desktop) {
        KWinComponents.Workspace.setCurrentDesktopForScreen(desktop, monitor);
    }

    function select(dx, dy) {
        selectedId = Layout.neighbour(rects, matchingIds(), selectedId, dx, dy);
    }

    function handleKey(event) {
        event.accepted = true;
        const plain = !(event.modifiers & ~Qt.KeypadModifier);
        switch (event.key) {
        case Qt.Key_Escape:
            if (query !== "") {
                searchField.clear();
            } else {
                effect.deactivate();
            }
            return;
        case Qt.Key_Left:
            select(-1, 0);
            return;
        case Qt.Key_Right:
            select(1, 0);
            return;
        case Qt.Key_Up:
            select(0, -1);
            return;
        case Qt.Key_Down:
            select(0, 1);
            return;
        case Qt.Key_Return:
        case Qt.Key_Enter:
            open(selectedId);
            return;
        }
        if (plain && settings.ShowNumbers && query === "" && event.key >= Qt.Key_1 && event.key <= Qt.Key_9
                && event.key - Qt.Key_1 < order.length) {
            open(order[event.key - Qt.Key_1]);
            return;
        }
        event.accepted = false;
    }

    onQueryChanged: selectedId = query === "" ? "" : (matchingIds()[0] ?? "")

    Keys.onPressed: event => handleKey(event)

    KWinComponents.DesktopBackground {
        id: wallpaper
        anchors.fill: parent
        activity: KWinComponents.Workspace.currentActivity
        desktop: root.currentDesktop
        outputName: root.targetScreen.name

        layer.enabled: root.settings.Background === "blur" && root.progress > 0
        layer.effect: MultiEffect {
            autoPaddingEnabled: false
            blurEnabled: true
            blurMax: 64
            blur: root.progress
        }
    }

    Rectangle {
        anchors.fill: parent
        color: root.settings.Background === "plain" ? Kirigami.Theme.backgroundColor : "black"
        opacity: root.progress * ({ plain: 1, dim: 0.65 }[root.settings.Background] ?? 0.35)
    }

    TapHandler {
        onTapped: effect.deactivate()
    }

    DesktopBar {
        id: desktopBar

        readonly property string edge: root.settings.BarEdge
        readonly property real slide: (1 - root.progress) * thickness

        visible: edge !== "off"
        view: root
        horizontal: edge === "top" || edge === "bottom"
        thumbWidth: root.settings.BarSize
        x: edge === "right" ? root.width - width + slide : edge === "left" ? -slide : 0
        y: edge === "bottom" ? root.height - height + slide : edge === "top" ? -slide : 0
        width: horizontal ? root.width : thickness
        height: horizontal ? thickness : root.height
    }

    TextMetrics {
        id: headerMetrics
        font: Kirigami.Theme.defaultFont
        text: "Ag"
    }

    Item {
        id: windowArea

        readonly property real margin: Kirigami.Units.gridUnit * 1.5
        readonly property real searchSpace: root.searchable ? searchField.height + Kirigami.Units.gridUnit : 0

        x: margin + (desktopBar.edge === "left" ? desktopBar.thickness : 0)
        y: margin + searchSpace + (desktopBar.edge === "top" ? desktopBar.thickness : 0)
        width: root.width - margin * 2 - (desktopBar.visible && !desktopBar.horizontal ? desktopBar.thickness : 0)
        height: root.height - margin * 2 - searchSpace - (desktopBar.visible && desktopBar.horizontal ? desktopBar.thickness : 0)
        onXChanged: root.scheduleRelayout()
        onYChanged: root.scheduleRelayout()
        onWidthChanged: root.scheduleRelayout()
        onHeightChanged: root.scheduleRelayout()
    }

    PC3.TextField {
        id: searchField
        visible: root.searchable
        opacity: root.progress
        anchors.bottom: windowArea.top
        anchors.bottomMargin: Kirigami.Units.gridUnit
        anchors.horizontalCenter: windowArea.horizontalCenter
        width: Math.min(windowArea.width, Kirigami.Units.gridUnit * 20)
        placeholderText: i18nd("plasmaqol", "Type to find a window")
        Keys.priority: Keys.BeforeItem
        Keys.onPressed: event => root.handleKey(event)
    }

    // Says which number this monitor has, wherever numbers are used.
    MonitorBadge {
        visible: root.perMonitor || (root.settings.AllMonitors && root.monitors.length > 1)
        opacity: root.progress
        anchors.left: windowArea.left
        anchors.bottom: windowArea.top
        anchors.bottomMargin: root.searchable ? Kirigami.Units.gridUnit + (searchField.height - height) / 2 : 1
        number: root.monitorNumber(root.targetScreen)
        lit: true
    }

    Repeater {
        model: root.frames

        Rectangle {
            id: frame

            required property var modelData
            readonly property bool dropTarget: root.dropDesktop !== null && modelData.desktop === root.dropDesktop

            opacity: root.progress
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            radius: Kirigami.Units.cornerRadius * 2
            color: dropTarget ? Qt.alpha(Kirigami.Theme.highlightColor, 0.25) : Qt.alpha(Kirigami.Theme.textColor, 0.07)
            border.width: dropTarget ? 3 : 0
            border.color: Kirigami.Theme.highlightColor

            PC3.Label {
                anchors.top: parent.top
                anchors.topMargin: Kirigami.Units.largeSpacing
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth, parent.width - Kirigami.Units.largeSpacing * 2)
                elide: Text.ElideRight
                font.bold: true
                text: frame.modelData.name
                textFormat: Text.PlainText
            }
        }
    }

    Repeater {
        id: tiles
        model: KWinComponents.WindowModel {}
        onItemAdded: root.scheduleRelayout()
        onItemRemoved: root.scheduleRelayout()

        WindowTile {
            view: root
        }
    }
}
