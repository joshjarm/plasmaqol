// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    property var settings

    property string bannerMessage: ""

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: root.controller.refresh()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Page header (matches Mockup 1)
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            Layout.bottomMargin: 14
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Network Shares")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("SMB / Windows / NAS folders mounted on this PC")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.ToolButton {
                icon.name: "view-refresh"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Refresh share status (Ctrl+R)")
                onClicked: root.controller.refresh()
            }

            Controls.AbstractButton {
                id: addShareBtn
                implicitHeight: 34
                leftPadding: 14
                rightPadding: 14
                onClicked: {
                    root.bannerMessage = i18n("The Add Share wizard arrives in Milestone M2. Milestone M1 comes next with live discovery of existing CIFS mounts.")
                }

                background: Rectangle {
                    radius: 6
                    color: addShareBtn.down
                        ? Qt.darker(Kirigami.Theme.highlightColor, 1.15)
                        : (addShareBtn.hovered
                            ? Qt.lighter(Kirigami.Theme.highlightColor, 1.08)
                            : Kirigami.Theme.highlightColor)
                }

                contentItem: RowLayout {
                    spacing: 6

                    Kirigami.Icon {
                        source: "list-add"
                        implicitWidth: 16
                        implicitHeight: 16
                        color: Kirigami.Theme.highlightedTextColor
                    }

                    Controls.Label {
                        text: i18n("Add Share")
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.highlightedTextColor
                    }
                }
            }
        }

        // Filter chips row
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 14
            spacing: 8

            Repeater {
                model: [
                    { key: "all", label: i18n("All"), count: root.controller.totalCount },
                    { key: "mounted", label: i18n("Mounted"), count: root.controller.mountedCount },
                    { key: "problems", label: i18n("Problems"), count: root.controller.problemCount }
                ]

                delegate: Controls.AbstractButton {
                    id: chip
                    required property var modelData
                    readonly property bool selected: root.settings.activeFilter === modelData.key

                    implicitHeight: 28
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 4
                    bottomPadding: 4
                    onClicked: root.settings.activeFilter = modelData.key

                    background: Rectangle {
                        radius: height / 2
                        color: chip.selected
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.18)
                            : (chip.hovered ? Kirigami.Theme.alternateBackgroundColor : "transparent")
                        border.width: 1
                        border.color: chip.selected
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.65)
                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.18)
                    }

                    contentItem: RowLayout {
                        spacing: 6

                        Controls.Label {
                            text: chip.modelData.label
                            font.pixelSize: 13
                            font.weight: chip.selected ? Font.Medium : Font.Normal
                            color: chip.selected ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        }

                        Controls.Label {
                            text: String(chip.modelData.count)
                            font.pixelSize: 12
                            font.weight: chip.selected ? Font.DemiBold : Font.Normal
                            color: chip.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }
        }

        // Optional info banner
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: visible ? 14 : 0
            visible: root.bannerMessage.length > 0
            text: root.bannerMessage
            type: Kirigami.MessageType.Information
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) {
                    root.bannerMessage = ""
                }
            }
        }

        // Main list / M0 empty state card
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 20

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                implicitHeight: emptyCol.implicitHeight + 48
                radius: 8
                color: Kirigami.Theme.alternateBackgroundColor
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.12)

                ColumnLayout {
                    id: emptyCol
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 48, 520)
                    spacing: 10

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        width: 52
                        height: 52
                        radius: 12
                        color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                       Kirigami.Theme.highlightColor.g,
                                       Kirigami.Theme.highlightColor.b, 0.16)

                        Kirigami.Icon {
                            anchors.centerIn: parent
                            source: "network-server-symbolic"
                            width: 26
                            height: 26
                            color: Kirigami.Theme.highlightColor
                        }
                    }

                    Kirigami.Heading {
                        Layout.alignment: Qt.AlignHCenter
                        text: i18n("No network shares listed yet")
                        level: 3
                    }

                    Controls.Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        color: Kirigami.Theme.disabledTextColor
                        text: i18n("This is the Milestone M0 application shell. In Milestone M1, this view will list live systemd CIFS mounts, /etc/fstab shares, and mounted network folders with real-time status and Dolphin integration.")
                    }
                }
            }
        }

        // Bottom status bar (matches Mockup 1)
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
                    text: i18n("%1 managed · %2 external",
                               root.controller.managedCount,
                               root.controller.externalCount)
                }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: root.controller.passwordlessEnabled
                        ? i18n("Mount without password: On")
                        : i18n("Mount without password: Off")
                }

                Item { Layout.fillWidth: true }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: root.controller.lastCheckedLabel
                }
            }
        }
    }
}
