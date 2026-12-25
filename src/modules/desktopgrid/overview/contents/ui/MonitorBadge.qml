// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PC3

/// A little monitor with its number. The main monitor is number 1.
Item {
    id: badge

    property int number: 0
    property bool lit: false

    implicitWidth: Math.round(Kirigami.Units.gridUnit * 1.6)
    implicitHeight: panel.height + foot.height

    Rectangle {
        id: panel
        width: parent.width
        height: Math.round(Kirigami.Units.gridUnit * 1.15)
        radius: 3
        color: badge.lit ? Kirigami.Theme.highlightColor : Kirigami.Theme.backgroundColor
        border.width: 1
        border.color: badge.lit ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.6)

        PC3.Label {
            anchors.centerIn: parent
            font.bold: true
            color: badge.lit ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
            text: badge.number
        }
    }

    Rectangle {
        id: foot
        anchors.top: panel.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.round(parent.width * 0.5)
        height: 3
        color: panel.border.color
    }
}
