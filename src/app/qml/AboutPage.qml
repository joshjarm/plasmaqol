// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.ScrollView {
    id: root

    property var info: ({})

    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: 16

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 24
            spacing: 16

            Image {
                source: "qrc:/qt/qml/io/github/joshjarm/plasmaqol/icons/io.github.joshjarm.plasmaqol.svg"
                sourceSize.width: 56
                sourceSize.height: 56
                Layout.preferredWidth: 56
                Layout.preferredHeight: 56
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                RowLayout {
                    spacing: 10

                    Kirigami.Heading {
                        text: root.info.name || i18n("PlasmaQoL")
                        level: 1
                        font.weight: Font.DemiBold
                    }

                    Rectangle {
                        radius: 4
                        implicitHeight: 22
                        implicitWidth: verLbl.implicitWidth + 12
                        color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                       Kirigami.Theme.highlightColor.g,
                                       Kirigami.Theme.highlightColor.b, 0.16)

                        Controls.Label {
                            id: verLbl
                            anchors.centerIn: parent
                            text: "v" + (root.info.version || "0.1.0")
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: Kirigami.Theme.highlightColor
                        }
                    }
                }

                Controls.Label {
                    text: root.info.shortDescription || i18n("Quality-of-life suite for KDE Plasma 6")
                    color: Kirigami.Theme.disabledTextColor
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            implicitHeight: infoCol.implicitHeight + 32
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: infoCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: root.info.otherText || ""
                }

                Kirigami.Separator { Layout.fillWidth: true }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 20
                    rowSpacing: 8

                    Controls.Label {
                        text: i18n("License")
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        text: root.info.license || "GPL-3.0-or-later"
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }

                    Controls.Label {
                        text: i18n("Source code")
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        text: "<a href=\"" + (root.info.homepage || "") + "\">"
                              + (root.info.homepage || "") + "</a>"
                        linkColor: Kirigami.Theme.linkColor
                        onLinkActivated: function(link) { Qt.openUrlExternally(link) }
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.NoButton
                            cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                        }
                    }

                    Controls.Label {
                        text: i18n("Runtime stack")
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        text: i18n("Qt %1 · KDE Frameworks %2 · Kirigami",
                                   root.info.qtVersion || "",
                                   root.info.kfVersion || "")
                    }
                }
            }
        }
    }
}
