// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import "overview/contents/code/layout.js" as Layout

/// A small picture of the overview with example windows. Placement comes from the same code as the real one.
Rectangle {
    id: preview

    required property var design
    required property var desktops
    required property real screenWidth
    required property real screenHeight
    required property int monitorCount

    readonly property real factor: width / Math.max(1, screenWidth)
    readonly property bool showBar: design.barEdge !== "off"
    readonly property bool barHorizontal: design.barEdge === "top" || design.barEdge === "bottom"
    readonly property real thumbWidth: design.barSize * factor
    readonly property real thumbHeight: thumbWidth * screenHeight / Math.max(1, screenWidth)
    readonly property real barThickness: showBar ? (barHorizontal ? thumbHeight + 15 : thumbWidth) + 12 : 0

    readonly property var examples: [
        { desktop: 0, app: i18n("Files"), title: i18n("Documents"), icon: "system-file-manager", w: 0.42, h: 0.55 },
        { desktop: 0, app: i18n("Browser"), title: i18n("News"), icon: "internet-web-browser", w: 0.6, h: 0.75 },
        { desktop: 1, app: i18n("Browser"), title: i18n("Inbox"), icon: "internet-web-browser", w: 0.6, h: 0.75 },
        { desktop: 2, app: i18n("Editor"), title: i18n("main.cpp"), icon: "accessories-text-editor", w: 0.5, h: 0.8 },
        { desktop: 2, app: i18n("Terminal"), title: i18n("Build"), icon: "utilities-terminal", w: 0.45, h: 0.45 },
        { desktop: 3, app: i18n("Music"), title: i18n("Playlist"), icon: "applications-multimedia", w: 0.5, h: 0.6 },
        { desktop: 1, app: i18n("Chat"), title: i18n("Messages"), icon: "dialog-messages", w: 0.4, h: 0.7, monitor: 2 }
    ]
    readonly property var windows: examples.map((example, index) => Object.assign({ id: String(index) }, example, {
        desktop: example.desktop % Math.max(1, desktops.length),
        width: example.w * width,
        height: example.h * height
    })).filter(example => (design.scope !== "current" || example.desktop === 0)
        && (!example.monitor || (design.allMonitors && monitorCount > 1)))

    readonly property var groups: {
        const byApp = design.groupBy === "app"
        const found = new Map()
        if (!byApp && design.scope !== "current") {
            desktops.forEach((desktop, index) => found.set(index, { key: index, windows: [] }))
        }
        for (const item of windows) {
            const key = byApp ? item.app : item.desktop
            if (!found.has(key)) {
                found.set(key, { key: key, windows: [] })
            }
            found.get(key).windows.push(item)
        }
        return [...found.values()].sort((a, b) => byApp ? a.key.localeCompare(b.key) : a.key - b.key)
    }
    readonly property var order: {
        const ids = []
        for (const group of groups) {
            group.windows.forEach(item => ids.push(item.id))
        }
        return ids
    }
    readonly property var placed: Layout.placeGroups(groups, {
        x: area.x, y: area.y, width: area.width, height: area.height
    }, {
        gap: design.gap * factor,
        padding: 6,
        headerHeight: 20,
        labelHeight: design.showTitles ? 16 : 0,
        emptyWidth: 60
    })

    implicitHeight: width * screenHeight / Math.max(1, screenWidth)
    clip: true

    Kirigami.Theme.inherit: false
    Kirigami.Theme.colorSet: Kirigami.Theme.Complementary

    color: Kirigami.Theme.backgroundColor
    gradient: design.background === "plain" ? null : wallpaper

    Gradient {
        id: wallpaper
        GradientStop { position: 0; color: preview.design.background === "dim" ? "#1d2d3a" : "#3f617c" }
        GradientStop { position: 1; color: preview.design.background === "dim" ? "#11181e" : "#22303d" }
    }

    Item {
        id: area
        readonly property real searchSpace: preview.design.showSearch ? 26 : 0
        x: 10 + (preview.design.barEdge === "left" ? preview.barThickness : 0)
        y: 10 + searchSpace + (preview.design.barEdge === "top" ? preview.barThickness : 0)
        width: preview.width - 20 - (preview.barHorizontal ? 0 : preview.barThickness)
        height: preview.height - 20 - searchSpace - (preview.barHorizontal ? preview.barThickness : 0)
    }

    Rectangle {
        visible: preview.showBar
        x: preview.design.barEdge === "right" ? preview.width - width : 0
        y: preview.design.barEdge === "bottom" ? preview.height - height : 0
        width: preview.barHorizontal ? preview.width : preview.barThickness
        height: preview.barHorizontal ? preview.barThickness : preview.height
        color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.75)

        Grid {
            anchors.centerIn: parent
            columns: preview.barHorizontal ? Math.max(1, preview.desktops.length) : 1
            spacing: 6

            Repeater {
                model: preview.desktops

                Column {
                    id: cell
                    required property var modelData
                    required property int index

                    Rectangle {
                        width: preview.thumbWidth
                        height: preview.thumbHeight
                        radius: 3
                        color: Qt.alpha(Kirigami.Theme.textColor, 0.08)
                        border.width: cell.index === 0 ? 2 : 1
                        border.color: cell.index === 0 ? Kirigami.Theme.highlightColor
                                                       : Qt.alpha(Kirigami.Theme.textColor, 0.35)
                    }

                    Controls.Label {
                        width: preview.thumbWidth
                        height: 15
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        font.pixelSize: 10
                        text: cell.modelData.name
                        textFormat: Text.PlainText
                    }
                }
            }
        }
    }

    Rectangle {
        visible: preview.design.showSearch
        anchors.bottom: area.top
        anchors.bottomMargin: 6
        anchors.horizontalCenter: area.horizontalCenter
        width: 170
        height: 20
        radius: 3
        color: Kirigami.Theme.textColor

        Controls.Label {
            anchors.verticalCenter: parent.verticalCenter
            x: 6
            font.pixelSize: 10
            color: Kirigami.Theme.backgroundColor
            text: i18n("Type to find a window")
        }
    }

    Repeater {
        model: preview.placed.frames

        Rectangle {
            required property var modelData

            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            radius: 5
            color: Qt.alpha(Kirigami.Theme.textColor, 0.07)

            Controls.Label {
                width: parent.width
                height: 20
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                font.pixelSize: 11
                font.bold: true
                text: preview.design.groupBy === "app" ? parent.modelData.key
                                                       : preview.desktops[parent.modelData.key]?.name ?? ""
                textFormat: Text.PlainText
            }
        }
    }

    Repeater {
        model: preview.windows

        Item {
            id: tile

            required property var modelData
            readonly property var place: preview.placed.rects[modelData.id]
            readonly property int number: preview.order.indexOf(modelData.id) + 1

            visible: place !== undefined
            x: place?.x ?? 0
            y: place?.y ?? 0
            width: place?.width ?? 0
            height: place?.height ?? 0

            Behavior on x { NumberAnimation { duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic } }

            Rectangle {
                anchors.fill: parent
                radius: 3
                color: "#eff0f1"
                clip: true

                Rectangle {
                    width: parent.width
                    height: 7
                    radius: 3
                    color: "#bdc3c7"
                }

                Column {
                    x: 8
                    y: 16
                    spacing: 6

                    Repeater {
                        model: [0.6, 0.75, 0.45]

                        Rectangle {
                            required property real modelData
                            width: tile.width * modelData
                            height: 4
                            color: "#d0d4d8"
                        }
                    }
                }

                Kirigami.Icon {
                    visible: preview.design.largeIcons
                    anchors.centerIn: parent
                    width: Math.min(40, parent.width * 0.5, parent.height * 0.6)
                    height: width
                    source: tile.modelData.icon
                }

                Rectangle {
                    visible: !!tile.modelData.monitor
                    x: 4
                    y: 11
                    width: 17
                    height: 12
                    radius: 2
                    color: Kirigami.Theme.backgroundColor
                    border.width: 1
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.6)

                    Controls.Label {
                        anchors.centerIn: parent
                        font.pixelSize: 9
                        font.bold: true
                        text: tile.modelData.monitor ?? ""
                    }
                }

                Rectangle {
                    visible: preview.design.showNumbers
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 3
                    width: 14
                    height: 14
                    radius: 3
                    color: Kirigami.Theme.backgroundColor

                    Controls.Label {
                        anchors.centerIn: parent
                        font.pixelSize: 10
                        font.bold: true
                        text: tile.number
                    }
                }
            }

            Row {
                visible: preview.design.showTitles
                anchors.top: parent.bottom
                anchors.topMargin: 2
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 3

                Kirigami.Icon {
                    width: 12
                    height: 12
                    source: tile.modelData.icon
                }

                Controls.Label {
                    width: Math.min(implicitWidth, tile.width - 15)
                    height: 12
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    font.pixelSize: 10
                    text: tile.modelData.title
                }
            }
        }
    }
}
