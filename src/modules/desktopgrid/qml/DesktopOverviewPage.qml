// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    property var shortcutsController
    property string bannerMessage: ""
    property bool bannerIsError: false

    readonly property bool active: controller.overviewEnabled
    // The design being edited. Apply sends it to KWin.
    property var draft: controller.overviewSettings
    readonly property bool changed: JSON.stringify(draft) !== JSON.stringify(controller.overviewSettings)

    readonly property int monitorCount: Application.screens.length
    readonly property bool desktopsPerMonitor: !!controller.viewportSettings.desktopsPerMonitor

    property var shortcut: null
    readonly property string shortcutText: shortcut && shortcut.activeKeys.length > 0 ? shortcut.activeKeys.join(", ") : ""

    function change(key, value) {
        draft = Object.assign({}, draft, { [key]: value })
    }

    function reloadShortcut() {
        const action = active ? "PlasmaQoL Overview" : "Overview"
        shortcut = shortcutsController ? shortcutsController.kwinActionsMatching([action])[0] ?? null : null
    }

    function showMessage(message, isError) {
        bannerMessage = message
        bannerIsError = isError
    }

    Component.onCompleted: reloadShortcut()

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.showMessage(message, isError)
        }
        function onOverviewChanged() {
            root.draft = root.controller.overviewSettings
            if (root.shortcutsController) {
                root.shortcutsController.refresh()
            }
            root.reloadShortcut()
        }
    }

    Connections {
        target: root.shortcutsController
        function onCountsChanged() {
            root.reloadShortcut()
        }
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: root.controller.refresh()
    }

    component Card: Rectangle {
        default property alias content: cardColumn.data
        property alias spacing: cardColumn.spacing

        implicitHeight: cardColumn.implicitHeight + 32
        radius: 10
        color: Kirigami.Theme.alternateBackgroundColor
        border.width: 1
        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.12)

        ColumnLayout {
            id: cardColumn
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12
        }
    }

    /// A row of buttons of which one is chosen
    component Choice: ColumnLayout {
        id: choice

        required property string label
        required property string key
        required property var options // [[value, label], ...]

        Layout.fillWidth: true
        spacing: 4

        Controls.Label {
            text: choice.label
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 2

            Repeater {
                model: choice.options

                Controls.Button {
                    required property var modelData

                    Layout.fillWidth: true
                    checkable: true
                    autoExclusive: true
                    checked: root.draft[choice.key] === modelData[0]
                    text: modelData[1]
                    Accessible.name: choice.label + ": " + modelData[1]
                    onClicked: root.change(choice.key, modelData[0])
                }
            }
        }
    }

    component Amount: ColumnLayout {
        id: amount

        required property string label
        required property string key
        property alias from: slider.from
        property alias to: slider.to
        property alias step: slider.stepSize

        Layout.fillWidth: true
        spacing: 0

        Controls.Label {
            text: amount.label
        }

        Controls.Slider {
            id: slider
            Layout.fillWidth: true
            value: root.draft[amount.key]
            Accessible.name: amount.label
            onMoved: root.change(amount.key, Math.round(value))
        }
    }

    component Toggle: Controls.Switch {
        required property string key

        Layout.fillWidth: true
        checked: !!root.draft[key]
        onToggled: root.change(key, checked)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            Layout.bottomMargin: 14
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Desktop Overview")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    Layout.fillWidth: true
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    text: root.shortcutText.length > 0
                        ? i18n("Design the screen that opens when you press %1", root.shortcutText)
                        : i18n("Design the screen that shows all your windows and desktops")
                }
            }

            Controls.Button {
                visible: root.active
                text: i18n("Back to Plasma's Default")
                icon.name: "edit-undo"
                onClicked: root.controller.restorePlasmaOverview()
            }

            Controls.Button {
                text: root.active ? i18n("Apply") : i18n("Use This Overview")
                icon.name: "dialog-ok-apply"
                highlighted: true
                enabled: !root.active || root.changed
                onClicked: root.controller.applyOverview(root.draft)
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: visible ? 10 : 0
            visible: root.bannerMessage.length > 0
            text: root.bannerMessage
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) root.bannerMessage = ""
            }
        }

        Controls.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            RowLayout {
                x: 26
                width: scroll.availableWidth - 52
                spacing: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Layout.bottomMargin: 20
                    spacing: 16

                    OverviewPreview {
                        Layout.fillWidth: true
                        design: root.draft
                        desktops: root.controller.desktops
                        screenWidth: Screen.width
                        screenHeight: Screen.height
                        monitorCount: root.monitorCount
                    }

                    Card {
                        Layout.fillWidth: true

                        RowLayout {
                            Layout.fillWidth: true

                            Kirigami.Heading {
                                Layout.fillWidth: true
                                level: 3
                                text: i18n("Your desktops")
                            }

                            Controls.Button {
                                text: i18n("Add Desktop")
                                icon.name: "list-add"
                                onClicked: root.controller.addDesktop()
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 16
                            rowSpacing: 6

                            Repeater {
                                model: root.controller.desktops

                                RowLayout {
                                    id: desktopRow
                                    required property var modelData

                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    spacing: 6

                                    Controls.Label {
                                        Layout.preferredWidth: 20
                                        horizontalAlignment: Text.AlignRight
                                        color: Kirigami.Theme.disabledTextColor
                                        text: desktopRow.modelData.number
                                    }

                                    Controls.TextField {
                                        Layout.fillWidth: true
                                        text: desktopRow.modelData.name
                                        Accessible.name: i18n("Name of desktop %1", desktopRow.modelData.number)
                                        onEditingFinished: {
                                            if (text.trim().length > 0 && text !== desktopRow.modelData.name) {
                                                root.controller.renameDesktop(desktopRow.modelData.id, text)
                                            }
                                        }
                                    }

                                    Controls.ToolButton {
                                        icon.name: "edit-delete"
                                        enabled: root.controller.desktopCount > 1
                                        text: i18n("Remove desktop")
                                        display: Controls.AbstractButton.IconOnly
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: text
                                        onClicked: root.controller.removeDesktop(desktopRow.modelData.id)
                                    }
                                }
                            }
                        }

                        Controls.Switch {
                            visible: root.monitorCount > 1 || checked
                            Layout.fillWidth: true
                            text: i18n("Each monitor can show a different desktop")
                            checked: root.desktopsPerMonitor
                            onToggled: root.controller.updateViewportSettings({ desktopsPerMonitor: checked })
                        }

                        Controls.Label {
                            visible: root.monitorCount > 1 && root.desktopsPerMonitor && root.active
                                && root.draft.barEdge !== "off"
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("In the overview, each desktop in the bar has a button for every monitor. Click one to show that desktop there.")
                        }
                    }

                    DesktopExtras {
                        Layout.fillWidth: true
                        controller: root.controller
                        onMessage: (text, isError) => root.showMessage(text, isError)
                    }
                }

                Card {
                    Layout.preferredWidth: 330
                    Layout.maximumWidth: 330
                    Layout.alignment: Qt.AlignTop
                    Layout.bottomMargin: 20

                    Kirigami.Heading {
                        level: 3
                        text: i18n("Desktop bar")
                    }

                    Choice {
                        label: i18n("Position")
                        key: "barEdge"
                        options: [["top", i18n("Top")], ["bottom", i18n("Bottom")], ["left", i18n("Left")],
                                  ["right", i18n("Right")], ["off", i18n("Off")]]
                    }

                    Amount {
                        enabled: root.draft.barEdge !== "off"
                        label: i18n("Size")
                        key: "barSize"
                        from: 100
                        to: 320
                        step: 20
                    }

                    Kirigami.Heading {
                        Layout.topMargin: 6
                        level: 3
                        text: i18n("Windows")
                    }

                    Choice {
                        label: i18n("Show windows from")
                        key: "scope"
                        options: [["all", i18n("All Desktops")], ["current", i18n("This Desktop")]]
                    }

                    Toggle {
                        visible: root.monitorCount > 1 || checked
                        text: i18n("Main monitor shows all monitors")
                        key: "allMonitors"
                    }

                    Choice {
                        label: i18n("Group by")
                        key: "groupBy"
                        options: [["desktop", i18n("Desktop")], ["app", i18n("App")]]
                    }

                    Amount {
                        label: i18n("Space between windows")
                        key: "gap"
                        from: 4
                        to: 80
                        step: 4
                    }

                    Choice {
                        label: i18n("Background")
                        key: "background"
                        options: [["blur", i18n("Blurred")], ["dim", i18n("Dimmed")], ["plain", i18n("Plain")]]
                    }

                    Toggle {
                        text: i18n("Leave out minimized windows")
                        key: "ignoreMinimized"
                    }

                    Kirigami.Heading {
                        Layout.topMargin: 6
                        level: 3
                        text: i18n("Finding a window")
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        Toggle {
                            text: i18n("App and title under each window")
                            key: "showTitles"
                        }

                        Toggle {
                            text: i18n("Search box")
                            key: "showSearch"
                        }

                        Toggle {
                            text: i18n("Jump with number keys")
                            key: "showNumbers"
                        }

                        Toggle {
                            text: i18n("Large app icon on each window")
                            key: "largeIcons"
                        }
                    }

                    Kirigami.Heading {
                        Layout.topMargin: 6
                        level: 3
                        text: i18n("Opening it")
                    }

                    RowLayout {
                        visible: root.shortcut !== null
                        Layout.fillWidth: true

                        Controls.Label {
                            Layout.fillWidth: true
                            text: i18n("Shortcut")
                        }

                        Controls.Button {
                            text: root.shortcutText || i18n("None")
                            icon.name: "input-keyboard"
                            Accessible.name: i18n("Change the shortcut, now %1", text)
                            onClicked: shortcutDialog.open()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Controls.Label {
                            Layout.fillWidth: true
                            text: i18n("Screen edge")
                        }

                        Controls.ComboBox {
                            Layout.preferredWidth: 170
                            textRole: "label"
                            valueRole: "edge"
                            model: [
                                { edge: -1, label: i18n("None") },
                                { edge: 7, label: i18n("Top left corner") },
                                { edge: 1, label: i18n("Top right corner") },
                                { edge: 5, label: i18n("Bottom left corner") },
                                { edge: 3, label: i18n("Bottom right corner") },
                                { edge: 0, label: i18n("Top edge") },
                                { edge: 4, label: i18n("Bottom edge") },
                                { edge: 6, label: i18n("Left edge") },
                                { edge: 2, label: i18n("Right edge") }
                            ]
                            currentIndex: Math.max(0, model.findIndex(item => item.edge === root.draft.screenEdge))
                            Accessible.name: i18n("Screen edge")
                            onActivated: root.change("screenEdge", currentValue)
                        }
                    }
                }
            }
        }
    }

    Controls.Dialog {
        id: shortcutDialog

        title: i18n("Shortcut for the Overview")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: 420
        standardButtons: Controls.Dialog.Cancel
        onOpened: captureBox.forceActiveFocus()

        contentItem: Rectangle {
            id: captureBox
            implicitHeight: 64
            radius: 8
            focus: true
            color: Qt.alpha(Kirigami.Theme.highlightColor, 0.14)
            border.width: 2
            border.color: Kirigami.Theme.highlightColor

            Controls.Label {
                anchors.centerIn: parent
                text: i18n("Press the new keys, or Escape to cancel")
            }

            Keys.onPressed: event => {
                event.accepted = true
                if (event.key === Qt.Key_Escape) {
                    shortcutDialog.close()
                    return
                }
                const keys = root.controller.formatKeyEvent(event.key, event.modifiers)
                if (keys && root.shortcut) {
                    root.shortcutsController.setShortcut(root.shortcut.componentId, root.shortcut.actionId, [keys])
                    shortcutDialog.close()
                }
            }
        }
    }
}
