// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    property string bannerMessage: ""
    property bool bannerIsError: false

    readonly property var activities: controller.activities

    Component.onCompleted: controller.refresh()

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: root.controller.refresh()
    }

    component Hint: Controls.Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Kirigami.Theme.disabledTextColor
    }

    component AppChip: Rectangle {
        id: chip

        required property var modelData
        property string activityId
        property string activityName

        implicitWidth: chipRow.implicitWidth + 12
        implicitHeight: chipRow.implicitHeight + 6
        radius: 8
        color: Qt.alpha(Kirigami.Theme.textColor, chipHover.hovered ? 0.12 : 0.06)
        border.width: 1
        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.15)

        HoverHandler {
            id: chipHover
        }

        Controls.ToolTip.visible: chipHover.hovered && modelData.others.length > 0
        Controls.ToolTip.text: i18n("Also in %1", modelData.others.join(", "))
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay

        RowLayout {
            id: chipRow
            anchors.centerIn: parent
            spacing: 6

            Kirigami.Icon {
                Layout.leftMargin: 2
                implicitWidth: 22
                implicitHeight: 22
                source: root.controller.availableIcon(chip.modelData.icon)
            }

            Controls.Label {
                Layout.maximumWidth: 220
                elide: Text.ElideRight
                text: chip.modelData.name
                textFormat: Text.PlainText
            }

            Controls.ToolButton {
                implicitWidth: 24
                implicitHeight: 24
                icon.name: "window-close-symbolic"
                icon.width: 12
                icon.height: 12
                Accessible.name: i18n("Remove %1 from %2", chip.modelData.name, chip.activityName)
                onClicked: root.controller.removeApp(chip.activityId, chip.modelData.id)
            }
        }
    }

    component ActivityCard: Rectangle {
        id: card

        required property var modelData

        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        implicitHeight: cardColumn.implicitHeight + 32
        radius: 10
        color: Kirigami.Theme.alternateBackgroundColor
        border.width: 1
        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.12)

        ColumnLayout {
            id: cardColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Kirigami.Icon {
                    implicitWidth: 32
                    implicitHeight: 32
                    source: card.modelData.icon || "preferences-desktop-activities"
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 3
                        elide: Text.ElideRight
                        text: card.modelData.name
                        textFormat: Text.PlainText
                    }

                    Hint {
                        visible: card.modelData.current
                        text: i18n("You are here")
                    }
                }

                Controls.Button {
                    icon.name: "list-add"
                    text: i18n("Choose Apps…")
                    Accessible.name: i18n("Choose apps for %1", card.modelData.name)
                    onClicked: chooseAppsDialog.openFor(card.modelData)
                }
            }

            Hint {
                visible: card.modelData.apps.length === 0
                text: i18n("No apps yet")
            }

            Flow {
                visible: card.modelData.apps.length > 0
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: card.modelData.apps

                    AppChip {
                        activityId: card.modelData.id
                        activityName: card.modelData.name
                    }
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: visible ? 12 : 0
            visible: root.bannerMessage !== ""
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Positive
            text: root.bannerMessage
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) {
                    root.bannerMessage = ""
                }
            }
        }

        Controls.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth

            ColumnLayout {
                width: scroll.availableWidth
                spacing: 16

                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 24
                    Layout.bottomMargin: 0
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Kirigami.Heading {
                            level: 1
                            text: i18n("Activities")
                        }

                        Hint {
                            text: i18n("Give each activity its own apps. Their windows always open and stay there, and windows that are already open move right away. All other apps open in the activity you are using.")
                        }
                    }

                    Controls.Button {
                        icon.name: "configure"
                        text: i18n("Manage Activities…")
                        onClicked: root.controller.openActivitySettings()
                    }
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    Layout.leftMargin: 24
                    Layout.rightMargin: 24
                    visible: root.activities.length < 2
                    text: root.activities.length === 0
                        ? i18n("Plasma's activity service is not running.")
                        : i18n("You have only one activity. Add another one under Manage Activities, then choose its apps here.")
                }

                GridLayout {
                    Layout.fillWidth: true
                    Layout.margins: 24
                    Layout.topMargin: 0
                    columns: scroll.availableWidth > 860 ? 2 : 1
                    columnSpacing: 16
                    rowSpacing: 16

                    Repeater {
                        model: root.activities

                        ActivityCard {}
                    }
                }
            }
        }
    }

    ChooseAppsDialog {
        id: chooseAppsDialog
        controller: root.controller
    }
}
