// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    required property var controller

    property var preview: ({})
    property string newPassword: ""
    property string errorText: ""

    modal: true
    padding: 0
    width: Math.min(760, parent ? parent.width - 48 : 760)
    height: Math.min(600, parent ? parent.height - 48 : 600)
    anchors.centerIn: parent
    closePolicy: Controls.Popup.CloseOnEscape

    function openForExternalShare(shareId) {
        preview = controller.takeOverPreview(shareId)
        newPassword = ""
        errorText = ""
        if (preview && preview.shareId) {
            open()
        }
    }

    Connections {
        target: root.controller
        function onApplyFinished(ok, errMsg) {
            if (!root.visible) return
            if (ok) {
                root.close()
            } else {
                root.errorText = errMsg
            }
        }
    }

    background: Rectangle {
        radius: 8
        color: Kirigami.Theme.backgroundColor
        border.width: 1
        border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                              Kirigami.Theme.textColor.g,
                              Kirigami.Theme.textColor.b, 0.2)
    }

    contentItem: ColumnLayout {
        spacing: 0

        // Header
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 54
            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.08)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 12

                Controls.Label {
                    Layout.fillWidth: true
                    text: i18n("Take over \"%1\" from /etc/fstab", root.preview.displayName || "")
                    textFormat: Text.PlainText
                    font.weight: Font.DemiBold
                    font.pixelSize: 14
                }

                Controls.ToolButton {
                    icon.name: "dialog-close"
                    onClicked: root.close()
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.12)
            }
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: 14

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: 22
                    spacing: 12

                    Kirigami.InlineMessage {
                        Layout.fillWidth: true
                        visible: root.errorText.length > 0
                        type: Kirigami.MessageType.Error
                        text: root.errorText
                        showCloseButton: true
                    }

                    Controls.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: i18n("PlasmaQoL will comment out line %1 of /etc/fstab (never deleting it), create managed systemd mount units for %2 → %3, and back up /etc/fstab first.",
                                   root.preview.fstabLineNumber || 0,
                                   root.preview.uncPath || "",
                                   root.preview.mountPoint || "")
                        textFormat: Text.PlainText
                    }

                    // Inline credentials migration prompt when fstab had username=/password=
                    Rectangle {
                        visible: !!root.preview.hasInlineCreds
                        Layout.fillWidth: true
                        implicitHeight: credCol.implicitHeight + 24
                        radius: 8
                        color: Qt.rgba(Kirigami.Theme.neutralTextColor.r,
                                       Kirigami.Theme.neutralTextColor.g,
                                       Kirigami.Theme.neutralTextColor.b, 0.14)
                        border.width: 1
                        border.color: Kirigami.Theme.neutralTextColor

                        ColumnLayout {
                            id: credCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            Controls.Label {
                                text: i18n("Inline credentials detected in /etc/fstab")
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 12
                                text: i18n("This fstab line stores username/password inline in a world-readable file. Enter the password for \"%1\" to migrate it into a protected root-only (0600) credentials file.",
                                           root.preview.username || "")
                                textFormat: Text.PlainText
                            }
                            Controls.TextField {
                                Layout.fillWidth: true
                                echoMode: TextInput.Password
                                placeholderText: i18n("Password for %1", root.preview.username || "account")
                                text: root.newPassword
                                onTextChanged: root.newPassword = text
                            }
                        }
                    }

                    // /etc/fstab diff preview
                    Controls.Label {
                        visible: !!root.preview.hasFstabLine
                        text: i18n("/etc/fstab change")
                        font.weight: Font.DemiBold
                    }

                    Rectangle {
                        visible: !!root.preview.hasFstabLine
                        Layout.fillWidth: true
                        implicitHeight: fstabDiffLbl.implicitHeight + 20
                        radius: 7
                        color: Qt.darker(Kirigami.Theme.backgroundColor, 1.25)
                        border.width: 1
                        border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)

                        Controls.Label {
                            id: fstabDiffLbl
                            anchors.fill: parent
                            anchors.margins: 10
                            font.family: "monospace"
                            font.pixelSize: 11
                            wrapMode: Text.WrapAnywhere
                            text: root.preview.fstabDiff || ""
                            textFormat: Text.PlainText
                        }
                    }

                    // New unit files preview
                    Controls.Label {
                        text: i18n("New systemd unit file(s)")
                        font.weight: Font.DemiBold
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: Math.min(200, unitPrevLbl.implicitHeight + 20)
                        radius: 7
                        color: Qt.darker(Kirigami.Theme.backgroundColor, 1.25)
                        border.width: 1
                        border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)

                        Controls.ScrollView {
                            anchors.fill: parent
                            anchors.margins: 10
                            clip: true
                            Controls.TextArea {
                                id: unitPrevLbl
                                readOnly: true
                                selectByMouse: true
                                font.family: "monospace"
                                font.pixelSize: 11
                                background: null
                                text: root.preview.unitsPreview || ""
                            }
                        }
                    }
                }
            }
        }

        // Footer
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 54
            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.08)

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.12)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20

                Controls.Button {
                    flat: true
                    text: i18n("Cancel")
                    enabled: !root.controller.busy
                    onClicked: root.close()
                }
                Item { Layout.fillWidth: true }
                Controls.Button {
                    text: root.controller.busy ? i18n("Applying…") : i18n("Apply Take Over")
                    icon.name: "object-locked"
                    highlighted: true
                    enabled: !root.controller.busy
                    onClicked: root.controller.takeOverExternalShare(root.preview.shareId, root.newPassword)
                }
            }
        }
    }
}
