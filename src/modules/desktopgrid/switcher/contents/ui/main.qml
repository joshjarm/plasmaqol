// SPDX-License-Identifier: GPL-3.0-or-later

// The Alt+Tab switcher designed in PlasmaQoL. KWin loads this file once and keeps it until the next login, so the
// design is read from settings.ini each time the switcher opens.

import QtCore
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWin
import org.kde.plasma.components as PlasmaComponents3
import org.kde.plasma.core as PlasmaCore

KWin.TabBoxSwitcher {
    id: tabBox

    component NumberBadge: Rectangle {
        required property int number
        required property bool selected
        implicitWidth: 22
        implicitHeight: 22
        radius: 6
        color: selected ? Kirigami.Theme.highlightColor : Qt.rgba(0.1, 0.11, 0.14, 0.85)

        Text {
            anchors.centerIn: parent
            text: String(parent.number)
            font.pixelSize: 11
            font.bold: true
            color: "#ffffff"
        }
    }

    Instantiator {
        active: tabBox.visible
        delegate: PlasmaCore.Dialog {
            id: dialog

            readonly property Settings design: Settings {
                category: "Switcher"
                location: Qt.resolvedUrl("../settings.ini")
                property string style: "grid"
                property string position: "center"
                property int thumbnailWidth: 240
                property bool showNumbers: true
                property bool showClose: true
                property bool dimMinimized: true
            }
            readonly property bool isList: design.style === "list"
            readonly property bool isDock: design.style === "dock"
            readonly property rect screen: tabBox.screenGeometry

            location: PlasmaCore.Types.Floating
            visible: true
            flags: Qt.ToolTip | Qt.X11BypassWindowManagerHint

            x: {
                if (design.position === "left") return screen.x + 20
                if (design.position === "right") return screen.x + screen.width - content.width - 20
                return screen.x + Math.round((screen.width - content.width) / 2)
            }
            y: {
                if (design.position === "top") return screen.y + 24
                if (design.position === "bottom") return screen.y + screen.height - content.height - 28
                return screen.y + Math.round((screen.height - content.height) / 2)
            }

            mainItem: FocusScope {
                id: content

                readonly property real aspect: Math.max(1.2, dialog.screen.width / Math.max(1, dialog.screen.height))
                readonly property int bottomSpace: dialog.isDock ? 44 : 12
                readonly property int columns: {
                    const fitting = Math.floor((dialog.screen.width * 0.88 - 24) / view.cellWidth)
                    return dialog.isList ? 1 : Math.max(1, Math.min(view.count, fitting))
                }
                // Whole rows only; the rest scrolls into view
                readonly property int rows: {
                    const fitting = Math.floor((dialog.screen.height * 0.74 - 12 - bottomSpace) / view.cellHeight)
                    return Math.max(1, Math.min(Math.ceil(view.count / columns), fitting))
                }

                focus: true
                width: columns * view.cellWidth + 24
                height: rows * view.cellHeight + 12 + bottomSpace

                GridView {
                    id: view
                    anchors.fill: parent
                    anchors.margins: 12
                    anchors.bottomMargin: content.bottomSpace
                    clip: true
                    focus: true
                    model: tabBox.model
                    currentIndex: tabBox.currentIndex
                    cellWidth: 12 + (dialog.isDock ? 112 : dialog.isList ? 380 : dialog.design.thumbnailWidth)
                    cellHeight: 12 + (dialog.isDock ? 108
                        : dialog.isList ? 54 : Math.round(dialog.design.thumbnailWidth / content.aspect) + 46)
                    keyNavigationWraps: true
                    highlightMoveDuration: 0
                    onCurrentIndexChanged: tabBox.currentIndex = currentIndex // Arrow keys move the view

                    delegate: Item {
                        id: cell
                        required property int index
                        required property var model
                        readonly property bool selected: index === tabBox.currentIndex
                        readonly property bool numbered: dialog.design.showNumbers && index < 9
                        readonly property bool closeable: dialog.design.showClose && !!model.closeable
                            && (selected || hover.hovered)

                        width: view.cellWidth
                        height: view.cellHeight

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 5
                            radius: 10
                            opacity: dialog.design.dimMinimized && cell.model.minimized && !cell.selected ? 0.52 : 1
                            color: cell.selected ? Qt.alpha(Kirigami.Theme.highlightColor, 0.24)
                                                 : Qt.alpha(Kirigami.Theme.backgroundColor, 0.65)
                            border.width: cell.selected ? 2 : 1
                            border.color: cell.selected ? Kirigami.Theme.highlightColor
                                                        : Qt.alpha(Kirigami.Theme.textColor, 0.14)

                            HoverHandler {
                                id: hover
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: tabBox.model.activate(cell.index)
                            }

                            Loader {
                                anchors.fill: parent
                                anchors.margins: 8
                                active: !dialog.isList && !dialog.isDock
                                sourceComponent: ColumnLayout {
                                    spacing: 6

                                    KWin.WindowThumbnail {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        wId: cell.model.windowId

                                        NumberBadge {
                                            anchors { top: parent.top; left: parent.left; margins: 4 }
                                            visible: cell.numbered
                                            number: cell.index + 1
                                            selected: cell.selected
                                        }

                                        PlasmaComponents3.ToolButton {
                                            anchors { top: parent.top; right: parent.right; margins: 2 }
                                            visible: cell.closeable
                                            icon.name: "window-close"
                                            onClicked: tabBox.model.close(cell.index)
                                        }
                                    }

                                    RowLayout {
                                        spacing: 6

                                        Kirigami.Icon {
                                            Layout.preferredWidth: 18
                                            Layout.preferredHeight: 18
                                            source: cell.model.icon
                                        }
                                        PlasmaComponents3.Label {
                                            Layout.fillWidth: true
                                            text: cell.model.caption
                                            textFormat: Text.PlainText
                                            font.weight: cell.selected ? Font.DemiBold : Font.Normal
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }

                            Loader {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 8
                                active: dialog.isList
                                sourceComponent: RowLayout {
                                    spacing: 10

                                    NumberBadge {
                                        visible: cell.numbered
                                        number: cell.index + 1
                                        selected: cell.selected
                                    }
                                    Kirigami.Icon {
                                        Layout.preferredWidth: 26
                                        Layout.preferredHeight: 26
                                        source: cell.model.icon
                                    }
                                    PlasmaComponents3.Label {
                                        Layout.fillWidth: true
                                        text: cell.model.caption
                                        textFormat: Text.PlainText
                                        font.weight: cell.selected ? Font.DemiBold : Font.Normal
                                        elide: Text.ElideRight
                                    }
                                    PlasmaComponents3.Label {
                                        visible: dialog.design.dimMinimized && !!cell.model.minimized
                                        text: i18nd("plasmaqol", "Minimized")
                                        font: Kirigami.Theme.smallFont
                                        color: Kirigami.Theme.disabledTextColor
                                    }
                                    PlasmaComponents3.ToolButton {
                                        visible: cell.closeable
                                        icon.name: "window-close"
                                        onClicked: tabBox.model.close(cell.index)
                                    }
                                }
                            }

                            Loader {
                                anchors.centerIn: parent
                                active: dialog.isDock
                                sourceComponent: ColumnLayout {
                                    spacing: 4

                                    Kirigami.Icon {
                                        Layout.alignment: Qt.AlignHCenter
                                        Layout.preferredWidth: 52
                                        Layout.preferredHeight: 52
                                        source: cell.model.icon
                                    }
                                    PlasmaComponents3.Label {
                                        Layout.alignment: Qt.AlignHCenter
                                        visible: cell.numbered
                                        text: String(cell.index + 1)
                                        font.pixelSize: 10
                                        color: cell.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                                    }
                                }
                            }
                        }
                    }
                }

                // The dock shows only icons, so the title of the selected window goes below them
                PlasmaComponents3.Label {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12 }
                    visible: dialog.isDock
                    horizontalAlignment: Text.AlignHCenter
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    text: view.currentItem ? view.currentItem.model.caption : ""
                    textFormat: Text.PlainText
                }

                PlasmaComponents3.Label {
                    anchors.centerIn: parent
                    visible: view.count === 0
                    text: i18nd("plasmaqol", "No open windows")
                }
            }
        }
    }
}
