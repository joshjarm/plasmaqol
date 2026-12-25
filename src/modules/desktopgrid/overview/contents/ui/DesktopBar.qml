// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWinComponents
import org.kde.plasma.components as PC3

/// Previews of the virtual desktops, on any edge of the screen.
Rectangle {
    id: bar

    required property Item view
    required property bool horizontal
    required property real thumbWidth

    readonly property real thumbHeight: thumbWidth * view.height / Math.max(1, view.width)
    readonly property real spacing: Kirigami.Units.largeSpacing
    readonly property real cellHeight: thumbHeight + nameMetrics.height + Kirigami.Units.smallSpacing
    readonly property real thickness: (horizontal ? cellHeight : thumbWidth) + spacing * 2

    color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.75)

    /// The desktop whose preview is at a position, or null.
    function desktopAt(scenePosition) {
        if (!visible || !contains(mapFromItem(null, scenePosition))) {
            return null;
        }
        const point = list.contentItem.mapFromItem(null, scenePosition);
        return KWinComponents.Workspace.desktops[list.indexAt(point.x, point.y)] ?? null;
    }

    TextMetrics {
        id: nameMetrics
        font: Kirigami.Theme.defaultFont
        text: "Ag"
    }

    // Clicks between the previews must not close the overview.
    TapHandler {
        gesturePolicy: TapHandler.WithinBounds
    }

    ListView {
        id: list

        readonly property real length: count * ((bar.horizontal ? bar.thumbWidth : bar.cellHeight) + spacing)
            + addButton.width

        anchors.centerIn: parent
        width: bar.horizontal ? Math.min(length, bar.width - bar.spacing * 2) : bar.thumbWidth
        height: bar.horizontal ? bar.cellHeight : Math.min(length, bar.height - bar.spacing * 2)
        orientation: bar.horizontal ? ListView.Horizontal : ListView.Vertical
        spacing: bar.spacing
        interactive: length > (bar.horizontal ? width : height)
        clip: interactive
        currentIndex: KWinComponents.Workspace.desktops.indexOf(bar.view.currentDesktop)
        model: KWinComponents.Workspace.desktops

        delegate: Item {
            id: cell

            required property QtObject modelData
            required property int index
            readonly property bool current: modelData === bar.view.currentDesktop
            readonly property bool dropTarget: modelData === bar.view.dropDesktop

            width: bar.thumbWidth
            height: bar.cellHeight

            Item {
                id: preview
                width: bar.thumbWidth
                height: bar.thumbHeight
                clip: true

                Item {
                    width: bar.view.width
                    height: bar.view.height
                    scale: bar.thumbWidth / Math.max(1, width)
                    transformOrigin: Item.TopLeft

                    KWinComponents.DesktopBackground {
                        anchors.fill: parent
                        activity: KWinComponents.Workspace.currentActivity
                        desktop: cell.modelData
                        outputName: bar.view.targetScreen.name
                    }

                    Repeater {
                        model: KWinComponents.WindowFilterModel {
                            activity: KWinComponents.Workspace.currentActivity
                            desktop: cell.modelData
                            screenName: bar.view.targetScreen.name
                            windowModel: KWinComponents.WindowModel {}
                            minimizedWindows: false
                        }

                        KWinComponents.WindowThumbnail {
                            required property QtObject window

                            wId: window.internalId
                            x: window.x - bar.view.targetScreen.geometry.x
                            y: window.y - bar.view.targetScreen.geometry.y
                            z: window.stackingOrder
                            width: window.width
                            height: window.height
                        }
                    }
                }
            }

            Rectangle {
                anchors.fill: preview
                anchors.margins: -border.width
                color: "transparent"
                radius: Kirigami.Units.cornerRadius
                border.width: cell.dropTarget ? 5 : cell.current || hover.hovered ? 3 : 1
                border.color: cell.current || cell.dropTarget
                    ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.4)
            }

            PC3.Label {
                anchors.top: preview.bottom
                anchors.topMargin: Kirigami.Units.smallSpacing
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                font.bold: cell.current
                text: i18ndc("plasmaqol", "Desktop number and name", "%1  %2", cell.index + 1, cell.modelData.name)
                textFormat: Text.PlainText
            }

            HoverHandler {
                id: hover
            }

            TapHandler {
                gesturePolicy: TapHandler.WithinBounds
                onTapped: bar.view.switchTo(cell.modelData)
            }

            // Which monitors show this desktop. A click sends that monitor here.
            Row {
                visible: bar.view.perMonitor
                anchors.left: preview.left
                anchors.bottom: preview.bottom
                anchors.margins: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing

                Repeater {
                    model: bar.view.monitors

                    T.AbstractButton {
                        id: monitorButton

                        required property QtObject modelData
                        required property int index

                        implicitWidth: contentItem.implicitWidth
                        implicitHeight: contentItem.implicitHeight
                        focusPolicy: Qt.NoFocus
                        opacity: contentItem.lit || hovered ? 1 : 0.75
                        scale: hovered ? 1.15 : 1
                        text: i18nd("plasmaqol", "Show %1 on monitor %2", cell.modelData.name, index + 1)
                        onClicked: bar.view.showOnMonitor(modelData, cell.modelData)
                        contentItem: MonitorBadge {
                            number: monitorButton.index + 1
                            lit: bar.view.shownDesktops[monitorButton.index] === cell.modelData
                        }
                    }
                }
            }

            PC3.ToolButton {
                visible: hover.hovered && KWinComponents.Workspace.desktops.length > 1
                anchors.top: preview.top
                anchors.right: preview.right
                icon.name: "window-close"
                text: i18nd("plasmaqol", "Remove desktop")
                display: PC3.AbstractButton.IconOnly
                onClicked: KWinComponents.Workspace.removeDesktop(cell.modelData)
            }
        }

        footer: Item {
            width: bar.horizontal ? addButton.width + bar.spacing : bar.thumbWidth
            height: bar.horizontal ? bar.thumbHeight : addButton.height + bar.spacing
        }
    }

    PC3.ToolButton {
        id: addButton
        parent: list.footerItem
        anchors.centerIn: parent
        icon.name: "list-add"
        text: i18nd("plasmaqol", "Add desktop")
        display: PC3.AbstractButton.IconOnly
        onClicked: KWinComponents.Workspace.createDesktop(KWinComponents.Workspace.desktops.length, "")
    }
}
