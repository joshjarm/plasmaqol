// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.ScrollView {
    id: root

    property var settings

    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: 16

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            spacing: 2

            Kirigami.Heading {
                text: i18n("Settings")
                level: 1
                font.weight: Font.DemiBold
            }

            Controls.Label {
                text: i18n("Preferences saved in ~/.config/plasmaqolrc")
                color: Kirigami.Theme.disabledTextColor
            }
        }

        // General group card
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            implicitHeight: generalCol.implicitHeight + 32
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: generalCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Controls.Label {
                    text: i18n("GENERAL")
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                    color: Kirigami.Theme.disabledTextColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: i18n("Keep running in system tray")
                            font.weight: Font.Medium
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Show a Plasma system tray entry for quick mount/unmount actions and keep monitoring for share alerts when the window is closed.")
                        }
                    }

                    Controls.Switch {
                        checked: root.settings.trayEnabled
                        onToggled: root.settings.trayEnabled = checked
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: i18n("Start at login")
                            font.weight: Font.Medium
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Launch PlasmaQoL minimized to the tray when you sign in to Plasma so mount alerts stay active.")
                        }
                    }

                    Controls.Switch {
                        checked: root.settings.startAtLogin
                        onToggled: root.settings.startAtLogin = checked
                    }
                }
            }
        }

        // Network Shares group card
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            implicitHeight: sharesCol.implicitHeight + 32
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: sharesCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Controls.Label {
                    text: i18n("NETWORK SHARES")
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                    color: Kirigami.Theme.disabledTextColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: i18n("Default mount folder")
                            font.weight: Font.Medium
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Parent directory suggested for new shares. On Bazzite, /mnt is a symlink to /var/mnt, so /mnt paths are automatically converted to /var/mnt.")
                        }
                    }

                    Controls.TextField {
                        id: mountBaseField
                        Layout.preferredWidth: 220
                        text: root.settings.defaultMountBase
                        onEditingFinished: root.settings.defaultMountBase = text
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        RowLayout {
                            spacing: 8
                            Controls.Label {
                                text: i18n("Mount and unmount without password")
                                font.weight: Font.Medium
                            }
                            Rectangle {
                                radius: 4
                                implicitHeight: 18
                                implicitWidth: m5Lbl.implicitWidth + 10
                                color: "transparent"
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.2)
                                Controls.Label {
                                    id: m5Lbl
                                    anchors.centerIn: parent
                                    text: i18n("M5")
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Opt-in polkit rule allowing your active local session to start and stop only PlasmaQoL-managed mount units without prompting for a password.")
                        }
                    }

                    Controls.Switch {
                        enabled: false
                        checked: false
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 24

            Item { Layout.fillWidth: true }

            Controls.Button {
                text: i18n("Reset preferences")
                icon.name: "edit-reset"
                onClicked: root.settings.resetToDefaults()
            }
        }
    }
}
