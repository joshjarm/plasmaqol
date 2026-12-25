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

    readonly property var vp: controller ? controller.viewportSettings : ({})

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            Layout.bottomMargin: 14
            spacing: 2

            Kirigami.Heading {
                text: i18n("Alt+Tab")
                level: 1
                font.weight: Font.DemiBold
            }

            Controls.Label {
                Layout.fillWidth: true
                text: i18n("Choose how the window switcher looks and which windows it shows")
                color: Kirigami.Theme.disabledTextColor
                elide: Text.ElideRight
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
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width

                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.bottomMargin: 16
                    implicitHeight: tabBoxCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.12)

                    ColumnLayout {
                        id: tabBoxCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 12

                        // Primary (Alt+Tab) vs Alternative (Alt+~) tab toggle
                        RowLayout {
                            id: tabBoxProfileBar
                            property int activeTab: 0 // 0 = Primary [TabBox], 1 = Alternative [TabBoxAlternative]
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: [
                                    { idx: 0, label: i18n("Primary (Alt+Tab)") },
                                    { idx: 1, label: i18n("Alternative (Secondary Switcher)") }
                                ]
                                delegate: Controls.Button {
                                    required property var modelData
                                    checkable: true
                                    autoExclusive: true // A click on the chosen one must not switch it off
                                    checked: tabBoxProfileBar.activeTab === modelData.idx
                                    text: modelData.label
                                    onClicked: tabBoxProfileBar.activeTab = modelData.idx
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        // Layout selector (includes PlasmaQoL Custom + all 6 built-in KWin switchers)
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8

                            Repeater {
                                model: [
                                    { id: "plasmaqol_custom", label: i18n("★ PlasmaQoL Custom") },
                                    { id: "thumbnail_grid", label: i18n("Thumbnail Grid") },
                                    { id: "sidebar", label: i18n("Sidebar") },
                                    { id: "compact", label: i18n("Compact List") },
                                    { id: "big_icons", label: i18n("Large Icons") },
                                    { id: "coverswitch", label: i18n("Cover Switch (3D)") },
                                    { id: "flipswitch", label: i18n("Flip Switch (3D)") }
                                ]
                                delegate: Controls.Button {
                                    required property var modelData
                                    readonly property string activeLayoutId: tabBoxProfileBar.activeTab === 0
                                        ? (root.vp.tabBoxLayout || "thumbnail_grid")
                                        : (root.vp.tabBoxAltLayout || "compact")
                                    checkable: true
                                    checked: activeLayoutId === modelData.id
                                    highlighted: modelData.id === "plasmaqol_custom" && checked
                                    text: modelData.label
                                    onClicked: {
                                        if (tabBoxProfileBar.activeTab === 0) {
                                            root.controller.updateViewportSettings({ tabBoxLayout: modelData.id })
                                        } else {
                                            root.controller.updateViewportSettings({ tabBoxAltLayout: modelData.id })
                                        }
                                    }
                                }
                            }
                        }

                        // PlasmaQoL Custom Alt+Tab Designer (shown when PlasmaQoL Custom is selected!)
                        Rectangle {
                            readonly property bool usingCustom:
                                (tabBoxProfileBar.activeTab === 0 && (root.vp.tabBoxLayout || "") === "plasmaqol_custom") ||
                                (tabBoxProfileBar.activeTab === 1 && (root.vp.tabBoxAltLayout || "") === "plasmaqol_custom")
                            visible: usingCustom
                            Layout.fillWidth: true
                            implicitHeight: customTabCol.implicitHeight + 24
                            radius: 8
                            color: Kirigami.Theme.backgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.4)

                            ColumnLayout {
                                id: customTabCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 16

                                    // Left: Controls
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8
                                            Controls.Label {
                                                text: i18n("Card style:")
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                            }
                                            Repeater {
                                                model: [
                                                    { id: "grid", label: i18n("Thumbnails Grid") },
                                                    { id: "list", label: i18n("Compact List") },
                                                    { id: "dock", label: i18n("Icon Dock") }
                                                ]
                                                delegate: Controls.Button {
                                                    required property var modelData
                                                    checkable: true
                                                    checked: (root.vp.tabBoxCustomStyle || "grid") === modelData.id
                                                    text: modelData.label
                                                    onClicked: root.controller.updateViewportSettings({ tabBoxCustomStyle: modelData.id })
                                                }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8
                                            Controls.Label {
                                                text: i18n("Screen anchor:")
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                            }
                                            Repeater {
                                                model: [
                                                    { id: "center", label: i18n("Center") },
                                                    { id: "top", label: i18n("Top") },
                                                    { id: "bottom", label: i18n("Bottom") },
                                                    { id: "left", label: i18n("Left") },
                                                    { id: "right", label: i18n("Right") }
                                                ]
                                                delegate: Controls.Button {
                                                    required property var modelData
                                                    checkable: true
                                                    checked: (root.vp.tabBoxCustomPosition || "center") === modelData.id
                                                    text: modelData.label
                                                    onClicked: root.controller.updateViewportSettings({ tabBoxCustomPosition: modelData.id })
                                                }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            visible: (root.vp.tabBoxCustomStyle || "grid") === "grid"
                                            spacing: 10
                                            Controls.Label {
                                                text: i18n("Thumbnail width:")
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                            }
                                            Controls.Slider {
                                                id: thumbnailSlider
                                                Layout.preferredWidth: 160
                                                from: 160; to: 340; stepSize: 10
                                                value: root.vp.tabBoxCustomThumbWidth || 240
                                                onMoved: thumbnailTimer.restart()

                                                // Each change rewrites KWin's settings, so wait until the slider settles.
                                                Timer {
                                                    id: thumbnailTimer
                                                    interval: 300
                                                    onTriggered: root.controller.updateViewportSettings({ tabBoxCustomThumbWidth: Math.round(thumbnailSlider.value) })
                                                }
                                            }
                                            Controls.Label {
                                                font.weight: Font.Medium
                                                text: Math.round(thumbnailSlider.value) + " px"
                                            }
                                        }

                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 14
                                            Controls.CheckBox {
                                                text: i18n("Show 1–9 index badges")
                                                checked: root.vp.tabBoxCustomShowNumbers !== undefined ? !!root.vp.tabBoxCustomShowNumbers : true
                                                onToggled: root.controller.updateViewportSettings({ tabBoxCustomShowNumbers: checked })
                                            }
                                            Controls.CheckBox {
                                                text: i18n("Show close (×) button")
                                                checked: root.vp.tabBoxCustomShowClose !== undefined ? !!root.vp.tabBoxCustomShowClose : true
                                                onToggled: root.controller.updateViewportSettings({ tabBoxCustomShowClose: checked })
                                            }
                                            Controls.CheckBox {
                                                text: i18n("Dim minimized windows")
                                                checked: root.vp.tabBoxCustomDimMinimized !== undefined ? !!root.vp.tabBoxCustomDimMinimized : true
                                                onToggled: root.controller.updateViewportSettings({ tabBoxCustomDimMinimized: checked })
                                            }
                                        }
                                    }

                                    // Right: Live Mini Monitor Anchor Preview
                                    Rectangle {
                                        Layout.preferredWidth: 168
                                        Layout.preferredHeight: 102
                                        radius: 8
                                        color: Kirigami.Theme.alternateBackgroundColor
                                        border.width: 1
                                        border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                              Kirigami.Theme.textColor.g,
                                                              Kirigami.Theme.textColor.b, 0.18)

                                        readonly property string previewPos: root.vp.tabBoxCustomPosition || "center"
                                        readonly property string previewStyle: root.vp.tabBoxCustomStyle || "grid"

                                        Rectangle {
                                            radius: 5
                                            width: parent.previewStyle === "list" ? 56 : 104
                                            height: parent.previewStyle === "list" ? 66 : (parent.previewStyle === "dock" ? 28 : 44)
                                            x: parent.previewPos === "left" ? 8
                                                : (parent.previewPos === "right" ? parent.width - width - 8 : (parent.width - width) / 2)
                                            y: parent.previewPos === "top" ? 8
                                                : (parent.previewPos === "bottom" ? parent.height - height - 8 : (parent.height - height) / 2)
                                            color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                           Kirigami.Theme.highlightColor.g,
                                                           Kirigami.Theme.highlightColor.b, 0.25)
                                            border.width: 1.5
                                            border.color: Kirigami.Theme.highlightColor

                                            Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                                            Behavior on y { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                                            Controls.Label {
                                                anchors.centerIn: parent
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                                text: "Alt+Tab"
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Primary Switcher Behavior & Ordering
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: tabBoxProfileBar.activeTab === 0
                            spacing: 10

                            Flow {
                                Layout.fillWidth: true
                                spacing: 16

                                Controls.CheckBox {
                                    text: i18n("Current virtual desktop only")
                                    checked: root.vp.tabBoxCurrentDesktopOnly !== undefined ? !!root.vp.tabBoxCurrentDesktopOnly : true
                                    onToggled: root.controller.updateViewportSettings({ tabBoxCurrentDesktopOnly: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Current monitor only")
                                    checked: !!root.vp.tabBoxCurrentScreenOnly
                                    onToggled: root.controller.updateViewportSettings({ tabBoxCurrentScreenOnly: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Only one window per application")
                                    checked: !!root.vp.tabBoxOneWindowPerApp
                                    onToggled: root.controller.updateViewportSettings({ tabBoxOneWindowPerApp: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Group minimized windows at the end")
                                    checked: (root.vp.tabBoxOrderMinimized || 0) === 1
                                    onToggled: root.controller.updateViewportSettings({ tabBoxOrderMinimized: checked ? 1 : 0 })
                                }
                                Controls.CheckBox {
                                    text: i18n("Highlight selected window")
                                    checked: root.vp.tabBoxHighlightWindows !== undefined ? !!root.vp.tabBoxHighlightWindows : true
                                    onToggled: root.controller.updateViewportSettings({ tabBoxHighlightWindows: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Include 'Show Desktop' entry")
                                    checked: !!root.vp.tabBoxShowDesktop
                                    onToggled: root.controller.updateViewportSettings({ tabBoxShowDesktop: checked })
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 14

                                Controls.Label {
                                    text: i18n("Window order:")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Button {
                                    checkable: true
                                    checked: (root.vp.tabBoxSwitchingMode || 0) === 0
                                    text: i18n("Recently Used")
                                    onClicked: root.controller.updateViewportSettings({ tabBoxSwitchingMode: 0 })
                                }
                                Controls.Button {
                                    checkable: true
                                    checked: (root.vp.tabBoxSwitchingMode || 0) === 1
                                    text: i18n("Stacking Order")
                                    onClicked: root.controller.updateViewportSettings({ tabBoxSwitchingMode: 1 })
                                }

                                Item { Layout.preferredWidth: 12 }

                                Controls.Label {
                                    text: i18n("Popup delay:")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Slider {
                                    id: delaySlider
                                    Layout.preferredWidth: 150
                                    from: 0; to: 500; stepSize: 10
                                    value: root.vp.tabBoxDelayMs !== undefined ? root.vp.tabBoxDelayMs : 90
                                    onMoved: delayTimer.restart()

                                    Timer {
                                        id: delayTimer
                                        interval: 300
                                        onTriggered: root.controller.updateViewportSettings({ tabBoxDelayMs: Math.round(delaySlider.value) })
                                    }
                                }
                                Controls.Label {
                                    font.weight: Font.Medium
                                    text: Math.round(delaySlider.value) + " ms"
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }

                        // Alternative Switcher Behavior ([TabBoxAlternative])
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: tabBoxProfileBar.activeTab === 1
                            spacing: 10

                            Flow {
                                Layout.fillWidth: true
                                spacing: 16

                                Controls.CheckBox {
                                    text: i18n("Current virtual desktop only (uncheck to switch across ALL desktops)")
                                    checked: !!root.vp.tabBoxAltCurrentDesktopOnly
                                    onToggled: root.controller.updateViewportSettings({ tabBoxAltCurrentDesktopOnly: checked })
                                }
                                Controls.CheckBox {
                                    text: i18n("Only one window per application")
                                    checked: !!root.vp.tabBoxAltOneWindowPerApp
                                    onToggled: root.controller.updateViewportSettings({ tabBoxAltOneWindowPerApp: checked })
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Controls.Label {
                                    text: i18n("Alternative order:")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Button {
                                    checkable: true
                                    checked: (root.vp.tabBoxAltSwitchingMode || 0) === 0
                                    text: i18n("Recently Used")
                                    onClicked: root.controller.updateViewportSettings({ tabBoxAltSwitchingMode: 0 })
                                }
                                Controls.Button {
                                    checkable: true
                                    checked: (root.vp.tabBoxAltSwitchingMode || 0) === 1
                                    text: i18n("Stacking Order")
                                    onClicked: root.controller.updateViewportSettings({ tabBoxAltSwitchingMode: 1 })
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }
                    }
                }
            }
        }
    }
}
