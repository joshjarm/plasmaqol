// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Rectangle {
    id: root

    required property string shareId
    required property string displayName
    required property string uncPath
    required property string mountPoint
    required property bool managed
    required property string status
    required property string statusLabel
    required property bool isMounted
    required property bool isProblem
    required property string modeLabel
    required property bool hasUsage
    required property real usageRatio
    required property string usageText
    required property string statusDetail
    required property string errorSummary
    required property string externalSourceTag
    required property string fstabLine
    required property bool hasWol
    required property string wolMac
    required property bool networkAllowed
    required property string networkStatusNote
    required property bool readOnly

    property bool selected: false

    signal clicked()
    signal openRequested(string mountPoint)
    signal mountToggleRequested(string shareId, bool currentlyMounted)
    signal mountAnywayRequested(string shareId)
    signal wakeRequested(string shareId, bool mountAfterWake)
    signal fixRequested(string shareId)
    signal takeOverRequested(string shareId)
    signal copyFstabRequested(string fstabLine)
    signal detailsRequested(string shareId)
    signal editRequested(string shareId)
    signal removeRequested(string shareId)

    readonly property color statusColor: {
        if (status === "mounted") {
            return Kirigami.Theme.positiveTextColor
        }
        if (status === "ready" || status === "connecting") {
            return Kirigami.Theme.highlightColor
        }
        if (status === "unreachable" || status === "paused") {
            return Kirigami.Theme.neutralTextColor
        }
        if (status === "failed") {
            return Kirigami.Theme.negativeTextColor
        }
        return Kirigami.Theme.disabledTextColor
    }

    implicitHeight: Math.max(76, cardRow.implicitHeight + 28)
    radius: 8
    color: managed ? Kirigami.Theme.alternateBackgroundColor : "transparent"
    border.width: (managed || selected) ? (selected ? 1.5 : 1) : 0
    border.color: selected
        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                  Kirigami.Theme.highlightColor.g,
                  Kirigami.Theme.highlightColor.b, 0.75)
        : (managed
            ? Qt.rgba(Kirigami.Theme.textColor.r,
                      Kirigami.Theme.textColor.g,
                      Kirigami.Theme.textColor.b, 0.14)
            : Qt.rgba(Kirigami.Theme.textColor.r,
                      Kirigami.Theme.textColor.g,
                      Kirigami.Theme.textColor.b, 0.22))

    // Subtle dashed overlay border for external (unmanaged) shares matching Mockup 1
    Canvas {
        anchors.fill: parent
        visible: !root.managed && !root.selected
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            ctx.strokeStyle = Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.24)
            ctx.lineWidth = 1
            ctx.setLineDash([5, 4])
            var r = 8
            var x = 0.5
            var y = 0.5
            var w = width - 1
            var h = height - 1
            ctx.beginPath()
            ctx.moveTo(x + r, y)
            ctx.lineTo(x + w - r, y)
            ctx.quadraticCurveTo(x + w, y, x + w, y + r)
            ctx.lineTo(x + w, y + h - r)
            ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h)
            ctx.lineTo(x + r, y + h)
            ctx.quadraticCurveTo(x, y + h, x, y + h - r)
            ctx.lineTo(x, y + r)
            ctx.quadraticCurveTo(x, y, x + r, y)
            ctx.stroke()
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }

    MouseArea {
        anchors.fill: parent
        onClicked: root.clicked()
        onDoubleClicked: {
            if (root.managed) {
                root.detailsRequested(root.shareId)
            } else {
                root.openRequested(root.mountPoint)
            }
        }
    }

    RowLayout {
        id: cardRow
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 14
        anchors.topMargin: 14
        anchors.bottomMargin: 14
        spacing: 16

        // 1. Icon tile
        Rectangle {
            Layout.preferredWidth: 46
            Layout.preferredHeight: 46
            radius: 10
            color: {
                if (!root.managed) {
                    return Qt.rgba(Kirigami.Theme.textColor.r,
                                   Kirigami.Theme.textColor.g,
                                   Kirigami.Theme.textColor.b, 0.08)
                }
                if (root.isProblem) {
                    return Qt.rgba(Kirigami.Theme.negativeTextColor.r,
                                   Kirigami.Theme.negativeTextColor.g,
                                   Kirigami.Theme.negativeTextColor.b, 0.16)
                }
                return Qt.rgba(Kirigami.Theme.highlightColor.r,
                               Kirigami.Theme.highlightColor.g,
                               Kirigami.Theme.highlightColor.b, 0.16)
            }

            Kirigami.Icon {
                anchors.centerIn: parent
                width: 24
                height: 24
                source: root.managed ? "network-server-symbolic" : "text-x-generic-symbolic"
                color: !root.managed
                    ? Kirigami.Theme.disabledTextColor
                    : (root.isProblem ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.highlightColor)
            }
        }

        // 2. Display name & paths
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 180
            spacing: 3

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Controls.Label {
                    text: root.displayName
                    textFormat: Text.PlainText
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.maximumWidth: 260
                }

                Rectangle {
                    visible: root.readOnly
                    radius: 4
                    implicitHeight: 19
                    implicitWidth: roTagLbl.implicitWidth + 10
                    color: Qt.rgba(Kirigami.Theme.negativeTextColor.r,
                                   Kirigami.Theme.negativeTextColor.g,
                                   Kirigami.Theme.negativeTextColor.b, 0.18)
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.negativeTextColor.r,
                                          Kirigami.Theme.negativeTextColor.g,
                                          Kirigami.Theme.negativeTextColor.b, 0.55)

                    Controls.Label {
                        id: roTagLbl
                        anchors.centerIn: parent
                        text: i18n("Read-only")
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.negativeTextColor
                    }
                }

                Rectangle {
                    visible: !root.managed && root.externalSourceTag.length > 0
                    radius: 4
                    implicitHeight: 19
                    implicitWidth: extTagLbl.implicitWidth + 10
                    color: "transparent"
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.18)

                    Controls.Label {
                        id: extTagLbl
                        anchors.centerIn: parent
                        text: root.externalSourceTag
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }

            Controls.Label {
                Layout.fillWidth: true
                text: root.uncPath + "  →  " + root.mountPoint
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
                elide: Text.ElideMiddle
            }
        }

        // 3. Status pill + mode badge
        ColumnLayout {
            Layout.preferredWidth: 170
            Layout.maximumWidth: 170
            spacing: 5

            Rectangle {
                radius: height / 2
                implicitHeight: 22
                implicitWidth: statusPillRow.implicitWidth + 16
                color: Qt.rgba(root.statusColor.r, root.statusColor.g, root.statusColor.b, 0.16)

                RowLayout {
                    id: statusPillRow
                    anchors.centerIn: parent
                    spacing: 6

                    Rectangle {
                        implicitWidth: 7
                        implicitHeight: 7
                        radius: 4
                        color: root.statusColor
                    }

                    Controls.Label {
                        text: root.statusLabel
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: root.statusColor
                    }
                }
            }

            Rectangle {
                radius: 4
                implicitHeight: 19
                implicitWidth: modeLbl.implicitWidth + 10
                color: "transparent"
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.16)

                Controls.Label {
                    id: modeLbl
                    anchors.centerIn: parent
                    text: root.modeLabel
                    font.pixelSize: 11
                    color: Kirigami.Theme.disabledTextColor
                }
            }
        }

        // 4. Usage bar / detail / error text
        ColumnLayout {
            Layout.preferredWidth: 175
            Layout.maximumWidth: 175
            spacing: 5

            Rectangle {
                visible: root.hasUsage
                Layout.fillWidth: true
                implicitHeight: 6
                radius: 3
                color: Qt.darker(Kirigami.Theme.backgroundColor, 1.2)
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.12)

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: Math.max(4, parent.width * root.usageRatio)
                    radius: 3
                    color: root.usageRatio > 0.9
                        ? Kirigami.Theme.negativeTextColor
                        : Kirigami.Theme.highlightColor
                }
            }

            Controls.Label {
                Layout.fillWidth: true
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                color: root.isProblem ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                text: {
                    if (root.hasUsage) {
                        return root.usageText
                    }
                    if (root.isProblem && root.errorSummary.length > 0) {
                        return root.errorSummary
                    }
                    return root.statusDetail
                }
            }
        }

        // 5. Actions
        RowLayout {
            Layout.minimumWidth: 215
            spacing: 6

            Item { Layout.fillWidth: true }

            Controls.Button {
                visible: !root.isProblem
                text: i18n("Open")
                icon.name: "folder-open-symbolic"
                onClicked: root.openRequested(root.mountPoint)
            }

            Controls.Button {
                visible: root.managed && !root.isProblem
                text: root.isMounted ? i18n("Unmount") : i18n("Mount")
                icon.name: root.isMounted ? "media-eject-symbolic" : "media-playback-start-symbolic"
                onClicked: root.mountToggleRequested(root.shareId, root.isMounted)
            }

            Controls.Button {
                visible: root.managed && root.hasWol && root.status === "unreachable"
                text: i18n("Wake & Mount")
                icon.name: "network-wired"
                onClicked: root.wakeRequested(root.shareId, true)
            }

            Controls.AbstractButton {
                id: fixBtn
                visible: root.managed && root.isProblem
                implicitHeight: 30
                leftPadding: 12
                rightPadding: 12
                onClicked: root.fixRequested(root.shareId)

                background: Rectangle {
                    radius: 5
                    color: fixBtn.down
                        ? Qt.darker(Kirigami.Theme.highlightColor, 1.15)
                        : (fixBtn.hovered
                            ? Qt.lighter(Kirigami.Theme.highlightColor, 1.08)
                            : Kirigami.Theme.highlightColor)
                }

                contentItem: RowLayout {
                    spacing: 6

                    Kirigami.Icon {
                        source: "tools-wizard"
                        implicitWidth: 15
                        implicitHeight: 15
                        color: Kirigami.Theme.highlightedTextColor
                    }

                    Controls.Label {
                        text: i18n("Fix…")
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.highlightedTextColor
                    }
                }
            }

            Controls.Button {
                visible: !root.managed
                text: i18n("Take over…")
                onClicked: root.takeOverRequested(root.shareId)
            }

            Controls.ToolButton {
                id: overflowBtn
                icon.name: "overflow-menu"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("More actions")
                onClicked: cardMenu.popup(overflowBtn, 0, overflowBtn.height)

                Controls.Menu {
                    id: cardMenu

                    Controls.MenuItem {
                        visible: root.managed
                        height: visible ? implicitHeight : 0
                        text: i18n("View details & logs")
                        icon.name: "documentinfo"
                        onTriggered: root.detailsRequested(root.shareId)
                    }

                    Controls.MenuItem {
                        visible: root.managed
                        height: visible ? implicitHeight : 0
                        text: i18n("Edit options…")
                        icon.name: "document-edit"
                        onTriggered: root.editRequested(root.shareId)
                    }

                    Controls.MenuItem {
                        visible: root.managed && root.hasWol
                        height: visible ? implicitHeight : 0
                        text: i18n("Wake server (WoL)")
                        icon.name: "network-wired"
                        onTriggered: root.wakeRequested(root.shareId, false)
                    }

                    Controls.MenuItem {
                        visible: root.managed && !root.networkAllowed && !root.isMounted
                        height: visible ? implicitHeight : 0
                        text: i18n("Mount anyway (ignore network rule)")
                        icon.name: "media-playback-start-symbolic"
                        onTriggered: root.mountAnywayRequested(root.shareId)
                    }

                    Controls.MenuItem {
                        text: i18n("Copy as fstab line")
                        icon.name: "edit-copy"
                        onTriggered: root.copyFstabRequested(root.fstabLine)
                    }

                    Controls.MenuSeparator {
                        visible: root.managed
                        height: visible ? implicitHeight : 0
                    }

                    Controls.MenuItem {
                        visible: root.managed
                        height: visible ? implicitHeight : 0
                        text: i18n("Remove share…")
                        icon.name: "edit-delete"
                        onTriggered: root.removeRequested(root.shareId)
                    }
                }
            }
        }
    }
}
