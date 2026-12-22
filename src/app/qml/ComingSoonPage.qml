// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var moduleData: ({})
    signal backToShares()

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 480)
        spacing: 12

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 60
            implicitHeight: 60
            radius: 14
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            Kirigami.Icon {
                anchors.centerIn: parent
                source: root.moduleData.iconName || "plasma-symbolic"
                width: 30
                height: 30
                color: Kirigami.Theme.disabledTextColor
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 8

            Kirigami.Heading {
                text: root.moduleData.name || i18n("Upcoming Module")
                level: 2
            }

            Rectangle {
                radius: 4
                implicitHeight: 20
                implicitWidth: pillLbl.implicitWidth + 12
                color: "transparent"
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.5)

                Controls.Label {
                    id: pillLbl
                    anchors.centerIn: parent
                    text: i18n("Coming soon")
                    font.pixelSize: 11
                    color: Kirigami.Theme.highlightColor
                }
            }
        }

        Controls.Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: Kirigami.Theme.disabledTextColor
            text: root.moduleData.description
                || i18n("This module is part of the PlasmaQoL suite roadmap and will be built after Network Shares v1.")
        }

        Controls.Button {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 6
            text: i18n("Back to Network Shares")
            icon.name: "go-previous"
            onClicked: root.backToShares()
        }
    }
}
