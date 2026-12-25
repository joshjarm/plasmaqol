// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property var controller
    property string activityId: ""
    property string activityName: ""
    property var activityNames: ({}) // id → name
    property var apps: []
    property var chosen: ({}) // app id → true

    readonly property int chosenCount: Object.keys(chosen).length
    readonly property string allApps: i18n("All apps")
    readonly property string chosenApps: i18n("Chosen apps")
    readonly property var shownApps: {
        const text = searchField.text.trim().toLowerCase()
        const group = groupBox.currentText
        return apps.filter(app => (text === "" || app.name.toLowerCase().includes(text))
            && (group === allApps || (group === chosenApps ? !!chosen[app.id] : app.category === group)))
    }
    readonly property bool allShownChosen: shownApps.length > 0 && shownApps.every(app => chosen[app.id])

    function openFor(activity) {
        activityId = activity.id
        activityName = activity.name
        const names = {}
        for (const other of controller.activities) {
            names[other.id] = other.name
        }
        activityNames = names
        chosen = {}
        choose(activity.apps, true)
        reloadApps()
        searchField.clear()
        groupBox.currentIndex = 0
        open()
        searchField.forceActiveFocus()
    }

    function reloadApps() {
        apps = controller.apps()
        const group = groupBox.currentText
        groupBox.model = [allApps, chosenApps].concat([...new Set(apps.map(app => app.category))].filter(c => c !== "").sort())
        groupBox.currentIndex = Math.max(0, groupBox.find(group))
    }

    function choose(appList, on) {
        const next = Object.assign({}, chosen)
        for (const app of appList) {
            if (on) {
                next[app.id] = true
            } else {
                delete next[app.id]
            }
        }
        chosen = next
    }

    function otherActivities(app) {
        return app.activities.filter(id => id !== activityId && activityNames[id]).map(id => activityNames[id]).join(", ")
    }

    title: i18n("Apps in %1", activityName)
    modal: true
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 860, 860)
    height: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.height - 48 : 640, 640)
    standardButtons: Controls.Dialog.NoButton

    Connections {
        target: root.controller
        enabled: root.visible
        function onWindowPicked(appId) {
            root.reloadApps()
            root.choose([{ id: appId }], true)
            searchField.clear()
            groupBox.currentIndex = 1
        }
    }

    contentItem: ColumnLayout {
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Kirigami.SearchField {
                id: searchField
                Layout.fillWidth: true
                // Enter must not reach a button of the dialog.
                Keys.onReturnPressed: {
                    if (root.shownApps.length === 1) {
                        root.choose(root.shownApps, !root.allShownChosen)
                    }
                }
                Keys.onDownPressed: grid.forceActiveFocus()
            }

            Controls.ComboBox {
                id: groupBox
                Accessible.name: i18n("Show")
            }

            Controls.Button {
                // Choosing every app there is would be a mistake.
                enabled: root.shownApps.length > 0 && (searchField.text !== "" || groupBox.currentIndex > 0)
                text: root.allShownChosen ? i18n("Unselect All") : i18n("Select All")
                onClicked: root.choose(root.shownApps, !root.allShownChosen)
            }
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true

            GridView {
                id: grid
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                keyNavigationEnabled: true
                cellWidth: Math.floor(width / Math.max(1, Math.floor(width / 250)))
                cellHeight: 52
                model: root.shownApps

                delegate: Controls.ItemDelegate {
                    id: appItem

                    required property var modelData
                    required property int index
                    readonly property bool isChosen: !!root.chosen[modelData.id]
                    readonly property string others: root.otherActivities(modelData)

                    width: grid.cellWidth - 4
                    height: grid.cellHeight - 4
                    text: modelData.name
                    highlighted: GridView.isCurrentItem && grid.activeFocus
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: isChosen
                    onClicked: {
                        grid.currentIndex = index
                        root.choose([modelData], !isChosen)
                    }
                    Keys.onSpacePressed: clicked()

                    contentItem: RowLayout {
                        spacing: 8

                        Controls.CheckBox {
                            checked: appItem.isChosen
                            focusPolicy: Qt.NoFocus
                            Accessible.ignored: true
                            onToggled: {
                                appItem.clicked()
                                checked = Qt.binding(() => appItem.isChosen)
                            }
                        }

                        Kirigami.Icon {
                            implicitWidth: 28
                            implicitHeight: 28
                            source: root.controller.availableIcon(appItem.modelData.icon)
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0

                            Controls.Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: appItem.modelData.name
                                textFormat: Text.PlainText
                            }

                            Controls.Label {
                                visible: appItem.others !== ""
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                font: Kirigami.Theme.smallFont
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("In %1", appItem.others)
                                textFormat: Text.PlainText
                            }
                        }
                    }
                }

                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    visible: grid.count === 0
                    text: i18n("No apps found")
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Controls.Button {
                enabled: !root.controller.pickingWindow
                icon.name: "crosshairs"
                text: root.controller.pickingWindow ? i18n("Click a window…") : i18n("Pick a Window…")
                onClicked: root.controller.pickWindow()
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("For apps that are not in the list or don't move")
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }

            Controls.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                color: Kirigami.Theme.disabledTextColor
                text: i18np("1 app chosen", "%1 apps chosen", root.chosenCount)
            }

            Controls.Button {
                text: i18n("Cancel")
                onClicked: root.reject()
            }

            Controls.Button {
                icon.name: "dialog-ok-apply"
                text: i18n("Save")
                onClicked: {
                    if (root.controller.setApps(root.activityId, Object.keys(root.chosen))) {
                        root.accept()
                    } else {
                        root.reject() // The page shows why
                    }
                }
            }
        }
    }
}
