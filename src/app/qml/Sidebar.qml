// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Rectangle {
    id: root

    property bool compact: false
    property string currentSection: "shares"
    property var registryModel

    signal sectionSelected(string sectionId)

    color: Qt.darker(Kirigami.Theme.backgroundColor, 1.12)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        anchors.topMargin: 14
        anchors.bottomMargin: 14
        spacing: 4

        // Brand header
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: root.compact ? 0 : 8
            Layout.rightMargin: root.compact ? 0 : 8
            Layout.bottomMargin: 14
            spacing: 10

            Image {
                Layout.alignment: root.compact ? Qt.AlignHCenter : Qt.AlignVCenter
                Layout.fillWidth: root.compact
                source: "qrc:/qt/qml/io/github/joshjarm/plasmaqol/icons/io.github.joshjarm.plasmaqol.svg"
                sourceSize.width: 32
                sourceSize.height: 32
                fillMode: Image.PreserveAspectFit
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
            }

            ColumnLayout {
                visible: !root.compact
                Layout.fillWidth: true
                spacing: 0

                Controls.Label {
                    text: i18n("PlasmaQoL")
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Controls.Label {
                    text: i18n("Plasma quality-of-life")
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        // Section label
        Controls.Label {
            visible: !root.compact
            text: i18n("MODULES")
            font.pixelSize: 11
            font.weight: Font.Medium
            font.letterSpacing: 0.8
            color: Kirigami.Theme.disabledTextColor
            Layout.leftMargin: 10
            Layout.topMargin: 2
            Layout.bottomMargin: 4
        }

        // Registered suite modules
        Repeater {
            model: root.registryModel

            delegate: Controls.AbstractButton {
                id: navBtn
                required property string moduleId
                required property string name
                required property string iconName
                required property bool isReady
                required property string statusLabel
                required property int badgeCount

                readonly property bool selected: root.currentSection === moduleId

                Layout.fillWidth: true
                implicitHeight: 36
                onClicked: root.sectionSelected(moduleId)

                Controls.ToolTip.visible: hovered && root.compact
                Controls.ToolTip.text: isReady ? name : i18n("%1 (Soon)", name)

                background: Rectangle {
                    radius: 6
                    color: navBtn.selected
                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                  Kirigami.Theme.highlightColor.g,
                                  Kirigami.Theme.highlightColor.b, 0.18)
                        : (navBtn.hovered
                            ? Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.06)
                            : "transparent")

                    // Left active indicator bar matching Mockup 1
                    Rectangle {
                        visible: navBtn.selected
                        width: 3
                        radius: 2
                        anchors.left: parent.left
                        anchors.leftMargin: -10
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.topMargin: 7
                        anchors.bottomMargin: 7
                        color: Kirigami.Theme.highlightColor
                    }
                }

                contentItem: RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: root.compact ? 0 : 10
                    anchors.rightMargin: root.compact ? 0 : 10
                    spacing: 10

                    Kirigami.Icon {
                        source: navBtn.iconName
                        implicitWidth: 18
                        implicitHeight: 18
                        Layout.alignment: root.compact ? Qt.AlignCenter : Qt.AlignVCenter
                        Layout.fillWidth: root.compact
                        color: navBtn.selected
                            ? Kirigami.Theme.highlightColor
                            : (navBtn.isReady ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor)
                    }

                    Controls.Label {
                        visible: !root.compact
                        Layout.fillWidth: true
                        text: navBtn.name
                        font.pixelSize: 13
                        font.weight: navBtn.selected ? Font.Medium : Font.Normal
                        color: navBtn.selected
                            ? Kirigami.Theme.textColor
                            : (navBtn.isReady ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor)
                        elide: Text.ElideRight
                    }

                    // Active count badge (shown when module is ready and has items)
                    Rectangle {
                        visible: !root.compact && navBtn.isReady && navBtn.badgeCount > 0
                        radius: height / 2
                        implicitHeight: 19
                        implicitWidth: Math.max(22, badgeLbl.implicitWidth + 12)
                        color: navBtn.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.alternateBackgroundColor

                        Controls.Label {
                            id: badgeLbl
                            anchors.centerIn: parent
                            text: String(navBtn.badgeCount)
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            color: navBtn.selected ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                        }
                    }

                    // "Soon" pill for upcoming suite modules
                    Rectangle {
                        visible: !root.compact && !navBtn.isReady
                        radius: 4
                        implicitHeight: 18
                        implicitWidth: soonLbl.implicitWidth + 10
                        color: "transparent"
                        border.width: 1
                        border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.16)

                        Controls.Label {
                            id: soonLbl
                            anchors.centerIn: parent
                            text: navBtn.statusLabel
                            font.pixelSize: 11
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
        }

        Item { Layout.fillHeight: true }

        // Footer items: Settings & About
        Repeater {
            model: [
                { id: "settings", label: i18n("Settings"), icon: "settings-configure" },
                { id: "about", label: i18n("About"), icon: "help-about" }
            ]

            delegate: Controls.AbstractButton {
                id: footBtn
                required property var modelData
                readonly property bool selected: root.currentSection === modelData.id

                Layout.fillWidth: true
                implicitHeight: 36
                onClicked: root.sectionSelected(modelData.id)

                Controls.ToolTip.visible: hovered && root.compact
                Controls.ToolTip.text: modelData.label

                background: Rectangle {
                    radius: 6
                    color: footBtn.selected
                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                  Kirigami.Theme.highlightColor.g,
                                  Kirigami.Theme.highlightColor.b, 0.18)
                        : (footBtn.hovered
                            ? Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.06)
                            : "transparent")

                    Rectangle {
                        visible: footBtn.selected
                        width: 3
                        radius: 2
                        anchors.left: parent.left
                        anchors.leftMargin: -10
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.topMargin: 7
                        anchors.bottomMargin: 7
                        color: Kirigami.Theme.highlightColor
                    }
                }

                contentItem: RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: root.compact ? 0 : 10
                    anchors.rightMargin: root.compact ? 0 : 10
                    spacing: 10

                    Kirigami.Icon {
                        source: footBtn.modelData.icon
                        implicitWidth: 18
                        implicitHeight: 18
                        Layout.alignment: root.compact ? Qt.AlignCenter : Qt.AlignVCenter
                        Layout.fillWidth: root.compact
                        color: footBtn.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                    }

                    Controls.Label {
                        visible: !root.compact
                        Layout.fillWidth: true
                        text: footBtn.modelData.label
                        font.pixelSize: 13
                        font.weight: footBtn.selected ? Font.Medium : Font.Normal
                        color: Kirigami.Theme.textColor
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
