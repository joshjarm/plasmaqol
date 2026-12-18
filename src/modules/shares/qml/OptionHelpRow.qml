// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

ColumnLayout {
    id: root

    required property string label
    required property string summary
    property string technicalName: ""
    property string detailedHelp: ""
    property bool expandedHelp: false

    default property alias controlContent: controlSlot.data

    spacing: 4

    RowLayout {
        Layout.fillWidth: true
        spacing: 16

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3

            RowLayout {
                spacing: 6

                Controls.Label {
                    text: root.label
                    font.weight: Font.Medium
                }

                Controls.AbstractButton {
                    visible: root.detailedHelp.length > 0
                    implicitWidth: 18
                    implicitHeight: 18
                    onClicked: root.expandedHelp = !root.expandedHelp
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: i18n("Show detailed explanation")

                    background: Rectangle {
                        radius: 9
                        color: root.expandedHelp
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.2)
                            : "transparent"
                        border.width: 1
                        border.color: root.expandedHelp
                            ? Kirigami.Theme.highlightColor
                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.28)
                    }

                    contentItem: Controls.Label {
                        text: "?"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        color: root.expandedHelp ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                    }
                }
            }

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
                text: root.technicalName.length > 0
                    ? (root.summary + "  " + root.technicalName)
                    : root.summary
            }
        }

        RowLayout {
            id: controlSlot
            Layout.alignment: Qt.AlignVCenter
            spacing: 8
        }
    }

    // Expandable in-depth help box (core UX feature per DESIGN §4)
    Rectangle {
        visible: root.expandedHelp && root.detailedHelp.length > 0
        Layout.fillWidth: true
        Layout.topMargin: 4
        implicitHeight: detailLbl.implicitHeight + 16
        radius: 6
        color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                       Kirigami.Theme.highlightColor.g,
                       Kirigami.Theme.highlightColor.b, 0.1)
        border.width: 1
        border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                              Kirigami.Theme.highlightColor.g,
                              Kirigami.Theme.highlightColor.b, 0.3)

        Controls.Label {
            id: detailLbl
            anchors.fill: parent
            anchors.margins: 8
            wrapMode: Text.WordWrap
            font.pixelSize: 12
            text: root.detailedHelp
        }
    }
}
