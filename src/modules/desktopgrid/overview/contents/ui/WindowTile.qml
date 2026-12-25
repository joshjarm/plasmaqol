// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWinComponents
import org.kde.plasma.components as PC3

/// One window on the overview. Panels are drawn as well, so that they fade out instead of vanishing.
Item {
    id: tile

    required property QtObject window
    required property Item view

    readonly property string windowId: view.windowId(window)
    readonly property var target: view.rects[windowId]
    readonly property int number: view.order.indexOf(windowId) + 1
    readonly property bool found: view.matchesSearch(window)
    readonly property bool selected: view.selectedId === windowId

    // Whether the window can be seen without the overview, and so moves to its place instead of fading in.
    readonly property bool onDesktop: !window.minimized && window.output === view.targetScreen
        && (window.desktops.length === 0 || window.desktops.indexOf(view.currentDesktop) !== -1)
        && (window.activities.length === 0
            || window.activities.indexOf(KWinComponents.Workspace.currentActivity) !== -1)
    readonly property bool isPanel: window.dock && onDesktop

    readonly property real naturalX: window.x - view.targetScreen.geometry.x
    readonly property real naturalY: window.y - view.targetScreen.geometry.y

    // The place on the overview. Changes are animated, but the first one is not.
    property rect place: Qt.rect(naturalX, naturalY, window.width, window.height)
    property bool placed: false
    readonly property real travel: onDesktop ? view.progress : 1

    // Where the window was grabbed. It shrinks towards this point while it is dragged, so it stays under the pointer.
    property point grab

    visible: (target !== undefined || isPanel) && opacity > 0
    opacity: isPanel ? 1 - view.progress : (onDesktop ? 1 : view.progress)
    x: naturalX + (place.x - naturalX) * travel
    y: naturalY + (place.y - naturalY) * travel
    width: window.width + (place.width - window.width) * travel
    height: window.height + (place.height - window.height) * travel
    z: drag.active ? 100000 : window.stackingOrder

    onTargetChanged: {
        if (target) {
            place = Qt.rect(target.x, target.y, target.width, target.height);
            placed = true;
        }
    }

    Behavior on place {
        enabled: tile.placed && effect.activated
        PropertyAnimation {
            duration: effect.animationDuration
            easing.type: Easing.OutCubic
        }
    }

    Connections {
        target: tile.window
        function onDesktopsChanged() {
            tile.view.scheduleRelayout();
        }
        function onMinimizedChanged() {
            tile.view.scheduleRelayout();
        }
        function onOutputChanged() {
            tile.view.scheduleRelayout();
        }
        function onActivitiesChanged() {
            tile.view.scheduleRelayout();
        }
    }

    Item {
        id: content
        width: tile.width
        height: tile.height
        opacity: tile.found ? 1 : 0.18
        transform: Scale {
            origin.x: tile.grab.x
            origin.y: tile.grab.y
            xScale: drag.active ? 0.5 : 1
            yScale: xScale
        }

        Behavior on opacity {
            NumberAnimation { duration: Kirigami.Units.shortDuration }
        }

        KWinComponents.WindowThumbnail {
            anchors.fill: parent
            wId: tile.window.internalId
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -border.width
            visible: !tile.isPanel && !drag.active
                && (tile.selected || hover.hovered || (tile.view.query !== "" && tile.found))
            color: "transparent"
            radius: Kirigami.Units.cornerRadius
            border.width: tile.selected || hover.hovered ? 5 : 2
            border.color: Kirigami.Theme.highlightColor
        }

        Kirigami.Icon {
            visible: !tile.isPanel && tile.view.settings.LargeIcons
            opacity: tile.view.progress
            anchors.centerIn: parent
            width: Math.min(Kirigami.Units.iconSizes.enormous, parent.width * 0.5, parent.height * 0.6)
            height: width
            source: tile.window.icon
        }

        Rectangle {
            visible: !tile.isPanel && tile.view.settings.ShowNumbers && tile.view.query === ""
                && tile.number >= 1 && tile.number <= 9
            opacity: tile.view.progress
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Kirigami.Units.smallSpacing
            width: Math.max(height, numberLabel.implicitWidth + Kirigami.Units.largeSpacing)
            height: numberLabel.implicitHeight + Kirigami.Units.smallSpacing
            radius: Kirigami.Units.cornerRadius
            color: Kirigami.Theme.backgroundColor

            PC3.Label {
                id: numberLabel
                anchors.centerIn: parent
                font.bold: true
                text: tile.number
            }
        }

        MonitorBadge {
            visible: tile.window.output !== tile.view.targetScreen
            opacity: tile.view.progress
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: Kirigami.Units.smallSpacing
            number: tile.view.monitorNumber(tile.window.output)
        }

        PC3.ToolButton {
            visible: !tile.isPanel && hover.hovered && !drag.active && tile.window.closeable
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Kirigami.Units.smallSpacing
            icon.name: "window-close"
            text: i18nd("plasmaqol", "Close window")
            display: PC3.AbstractButton.IconOnly
            onClicked: tile.window.closeWindow()
            background: Rectangle {
                radius: Kirigami.Units.cornerRadius
                color: parent.hovered ? Kirigami.Theme.negativeBackgroundColor : Kirigami.Theme.backgroundColor
            }
        }

        HoverHandler {
            id: hover
            enabled: !tile.isPanel
        }

        TapHandler {
            enabled: !tile.isPanel
            onTapped: tile.view.open(tile.windowId)
        }

        TapHandler {
            enabled: !tile.isPanel && tile.window.closeable
            acceptedButtons: Qt.MiddleButton
            onTapped: tile.window.closeWindow()
        }

        DragHandler {
            id: drag
            enabled: !tile.isPanel
            onCentroidChanged: {
                if (active) {
                    tile.view.dragOver(tile.window, centroid.scenePosition);
                }
            }
            onActiveChanged: {
                if (active) {
                    tile.grab = tile.mapFromItem(null, centroid.scenePressPosition);
                } else {
                    tile.view.drop(tile.window);
                    content.x = 0;
                    content.y = 0;
                }
            }
        }
    }

    Row {
        visible: !tile.isPanel && !drag.active && tile.view.settings.ShowTitles
        opacity: tile.view.progress * content.opacity
        anchors.top: content.bottom
        anchors.topMargin: Kirigami.Units.smallSpacing
        anchors.horizontalCenter: content.horizontalCenter
        spacing: Kirigami.Units.smallSpacing

        Kirigami.Icon {
            width: Kirigami.Units.iconSizes.small
            height: width
            anchors.verticalCenter: parent.verticalCenter
            source: tile.window.icon
        }

        PC3.Label {
            width: Math.min(implicitWidth, tile.width - Kirigami.Units.iconSizes.small - parent.spacing)
            elide: Text.ElideRight
            text: tile.window.caption
            textFormat: Text.PlainText
        }
    }
}
