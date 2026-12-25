// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    required property var controller
    required property var settings

    modal: true
    padding: 0
    width: Math.min(940, parent ? parent.width - 40 : 940)
    height: Math.min(700, parent ? parent.height - 40 : 700)
    anchors.centerIn: parent
    closePolicy: Controls.Popup.CloseOnEscape

    property int step: 0 // 0..4
    property bool editMode: false
    property string editingShareId: ""

    // Step 1: Server & Protocol
    property string protocol: "cifs" // "cifs" | "nfs" | "sshfs"
    property string serverInput: ""
    property string serverHost: ""

    // Step 2: Sign in & Test connection
    property string authKind: "password" // "guest" | "password"
    property string username: ""
    property string password: ""
    property string domain: ""
    property bool showPassword: false
    property bool updateCredentials: true
    property bool encryptCredentials: true
    property var testResult: null // { ok, dialect, signingOn, signingKnown, visibleShareCount, shares, errorMessage, ntStatusCode }

    // Step 3: Shares (live enumeration + multi-select + manual fallback)
    property var discoveredShares: [] // [{ name, comment, isHidden }]
    property var selectedShareNames: [] // ["photos", "projects"]
    property bool showHiddenShares: false
    property string manualShareName: ""

    // Step 4: Per-share options drafts
    property var optionDrafts: [] // list of share option objects
    property int activeDraftIndex: 0
    property bool sameOptionsForAll: false
    property bool advancedExpanded: false

    // Step 5: Review
    property var previewFiles: []
    property int selectedPreviewIndex: 0
    property string errorText: ""

    function activeDraft() {
        if (optionDrafts.length === 0) {
            return {
                id: "", displayName: "", server: serverHost, shareName: "", mountPoint: "",
                addToPlaces: true, mode: "automount", idleTimeoutSec: 600, readOnly: false,
                vers: "auto", seal: false, cache: "strict", nobrl: false, noserverino: false,
                mfsymlinks: false, fileMode: "", dirMode: "", mountTimeoutSec: 30, extraOptions: ""
            }
        }
        var idx = Math.min(activeDraftIndex, optionDrafts.length - 1)
        return optionDrafts[idx]
    }

    function updateDraftField(field, value) {
        if (optionDrafts.length === 0) {
            return
        }
        var updated = optionDrafts.slice()
        if (sameOptionsForAll && field !== "displayName" && field !== "mountPoint" && field !== "shareName") {
            for (var i = 0; i < updated.length; ++i) {
                var copyAll = Object.assign({}, updated[i])
                copyAll[field] = value
                updated[i] = copyAll
            }
        } else {
            var idx = Math.min(activeDraftIndex, updated.length - 1)
            var copyOne = Object.assign({}, updated[idx])
            copyOne[field] = value
            updated[idx] = copyOne
        }
        optionDrafts = updated
    }

    function makeDefaultDraft(shareName) {
        return {
            id: "",
            displayName: shareName,
            server: serverHost.trim(),
            shareName: shareName,
            mountPoint: controller.suggestMountPoint(shareName),
            addToPlaces: true,
            mode: "automount",
            idleTimeoutSec: 600,
            readOnly: false,
            vers: "auto",
            seal: false,
            cache: "strict",
            nobrl: false,
            noserverino: false,
            mfsymlinks: false,
            fileMode: "",
            dirMode: "",
            mountTimeoutSec: 30,
            extraOptions: "",
            wolMac: "",
            wolWaitSec: 30,
            allowedNetworks: []
        }
    }

    function openForNew() {
        editMode = false
        editingShareId = ""
        protocol = "cifs"
        step = 0
        serverInput = ""
        serverHost = ""
        authKind = "password"
        username = ""
        password = ""
        domain = ""
        showPassword = false
        updateCredentials = true
        encryptCredentials = controller ? controller.systemdCredsAvailable : false
        testResult = null
        discoveredShares = []
        selectedShareNames = []
        showHiddenShares = false
        manualShareName = ""
        optionDrafts = []
        activeDraftIndex = 0
        sameOptionsForAll = false
        advancedExpanded = false
        previewFiles = []
        selectedPreviewIndex = 0
        errorText = ""
        open()
        controller.startDiscovery()
    }

    function openForEdit(shareMap) {
        if (!shareMap || !shareMap.id) {
            return
        }
        editMode = true
        editingShareId = shareMap.id
        protocol = shareMap.protocol || "cifs"
        serverHost = shareMap.server || ""
        serverInput = serverHost
        authKind = protocol === "nfs" ? "guest" : (shareMap.authKind || "guest")
        username = shareMap.username || ""
        password = ""
        domain = shareMap.domain || ""
        showPassword = false
        updateCredentials = false
        encryptCredentials = !!shareMap.encryptCredentials
        testResult = null
        discoveredShares = []
        selectedShareNames = [shareMap.shareName || ""]
        manualShareName = shareMap.shareName || ""
        optionDrafts = [{
            id: shareMap.id,
            displayName: shareMap.displayName || shareMap.shareName || "",
            server: serverHost,
            shareName: shareMap.shareName || "",
            mountPoint: shareMap.mountPoint || "",
            addToPlaces: shareMap.addToPlaces !== undefined ? shareMap.addToPlaces : true,
            mode: shareMap.mode || "automount",
            idleTimeoutSec: shareMap.idleTimeoutSec !== undefined ? shareMap.idleTimeoutSec : 600,
            readOnly: !!shareMap.readOnly,
            vers: shareMap.vers || "auto",
            seal: !!shareMap.seal,
            cache: shareMap.cache || "strict",
            nobrl: !!shareMap.nobrl,
            noserverino: !!shareMap.noserverino,
            mfsymlinks: !!shareMap.mfsymlinks,
            fileMode: shareMap.fileMode || "",
            dirMode: shareMap.dirMode || "",
            mountTimeoutSec: shareMap.mountTimeoutSec || 30,
            extraOptions: shareMap.extraOptions || "",
            wolMac: shareMap.wolMac || "",
            wolWaitSec: shareMap.wolWaitSec || 30,
            allowedNetworks: shareMap.allowedNetworks ? shareMap.allowedNetworks.slice() : []
        }]
        activeDraftIndex = 0
        sameOptionsForAll = false
        advancedExpanded = false
        previewFiles = []
        selectedPreviewIndex = 0
        errorText = ""
        step = 3
        open()
    }

    function buildFinalDraftList() {
        var list = []
        for (var i = 0; i < optionDrafts.length; ++i) {
            var d = optionDrafts[i]
            list.push({
                id: editMode ? editingShareId : (d.id || ""),
                protocol: protocol,
                displayName: (d.displayName || "").trim().length > 0 ? d.displayName.trim() : d.shareName,
                server: serverHost.trim(),
                shareName: (d.shareName || "").trim(),
                mountPoint: (d.mountPoint || "").trim(),
                authKind: authKind,
                encryptCredentials: authKind === "password" && encryptCredentials,
                username: username.trim(),
                domain: domain.trim(),
                mode: d.mode || "automount",
                idleTimeoutSec: d.idleTimeoutSec !== undefined ? d.idleTimeoutSec : 600,
                vers: d.vers || "auto",
                seal: !!d.seal,
                cache: d.cache || "strict",
                readOnly: !!d.readOnly,
                nobrl: !!d.nobrl,
                noserverino: !!d.noserverino,
                mfsymlinks: !!d.mfsymlinks,
                fileMode: (d.fileMode || "").trim(),
                dirMode: (d.dirMode || "").trim(),
                uid: controller.currentUid,
                gid: controller.currentGid,
                mountTimeoutSec: d.mountTimeoutSec || 30,
                extraOptions: (d.extraOptions || "").trim(),
                addToPlaces: d.addToPlaces !== undefined ? d.addToPlaces : true,
                wolMac: (d.wolMac || "").trim(),
                wolWaitSec: d.wolWaitSec || 30,
                allowedNetworks: d.allowedNetworks ? d.allowedNetworks.slice() : []
            })
        }
        return list
    }

    function toggleShareSelection(name) {
        var copy = selectedShareNames.slice()
        var idx = copy.indexOf(name)
        if (idx >= 0) {
            copy.splice(idx, 1)
        } else {
            copy.push(name)
        }
        selectedShareNames = copy
    }

    function runConnectionTest() {
        errorText = ""
        testResult = null
        controller.testConnection(serverHost, authKind === "guest", username.trim(), password, domain.trim())
    }

    function canAdvance() {
        if (step === 0) {
            return serverInput.trim().length > 0
        }
        if (step === 1) {
            if (authKind === "guest") {
                return true
            }
            return username.trim().length > 0 && (!updateCredentials || password.length > 0)
        }
        if (step === 2) {
            return selectedShareNames.length > 0 || manualShareName.trim().length > 0
        }
        if (step === 3) {
            if (optionDrafts.length === 0) {
                return false
            }
            for (var i = 0; i < optionDrafts.length; ++i) {
                if (!optionDrafts[i].mountPoint || optionDrafts[i].mountPoint.trim().length === 0) {
                    return false
                }
            }
            return true
        }
        return true
    }

    function goNext() {
        errorText = ""
        if (step === 0) {
            var parsed = controller.parseServerInput(serverInput)
            if (!parsed.server || parsed.server.length === 0) {
                errorText = i18n("Enter a server hostname, IP address, or smb:// URL.")
                return
            }
            controller.stopDiscovery()
            if (serverHost !== parsed.server) {
                testResult = null
                discoveredShares = []
                selectedShareNames = []
            }
            serverHost = parsed.server
            if (parsed.username && parsed.username.length > 0 && username.length === 0) {
                username = parsed.username
            }
            if (parsed.hasShare) {
                manualShareName = parsed.shareName
                selectedShareNames = [parsed.shareName]
            }
            if (protocol === "nfs") {
                authKind = "guest" // NFS goes by this PC's address, not by an account
                step = editMode ? 3 : 2
                return
            }
            step = 1
            return
        }
        if (step === 1) {
            if (editMode) {
                if (password.length > 0) {
                    updateCredentials = true
                }
                step = 3
                return
            }
            step = 2
            // Auto-enumerate shares if not already fetched by Test connection
            if (protocol === "cifs" && discoveredShares.length === 0 && !controller.probeBusy) {
                runConnectionTest()
            }
            return
        }
        if (step === 2) {
            var chosen = selectedShareNames.slice()
            if (manualShareName.trim().length > 0 && chosen.indexOf(manualShareName.trim()) < 0) {
                chosen.push(manualShareName.trim())
            }
            if (chosen.length === 0) {
                errorText = i18n("Select at least one share or enter a share name.")
                return
            }
            // Build or preserve per-share option drafts
            var drafts = []
            for (var i = 0; i < chosen.length; ++i) {
                var existing = null
                for (var j = 0; j < optionDrafts.length; ++j) {
                    if (optionDrafts[j].shareName === chosen[i]) {
                        existing = optionDrafts[j]
                        break
                    }
                }
                drafts.push(existing || makeDefaultDraft(chosen[i]))
            }
            optionDrafts = drafts
            activeDraftIndex = 0
            step = 3
            return
        }
        if (step === 3) {
            var finalDrafts = buildFinalDraftList()
            for (var k = 0; k < finalDrafts.length; ++k) {
                var validation = controller.validateDraftShare(finalDrafts[k])
                if (!validation.valid) {
                    activeDraftIndex = k
                    errorText = i18n("%1: %2", finalDrafts[k].shareName, validation.errors.join(" "))
                    return
                }
            }
            previewFiles = controller.buildReviewPreview(finalDrafts, updateCredentials && authKind === "password")
            selectedPreviewIndex = 0
            step = 4
            return
        }
        if (step === 4) {
            controller.applyDraftShares(buildFinalDraftList(), password, updateCredentials, editingShareId)
        }
    }

    function goBack() {
        errorText = ""
        if (editMode && step === 3) {
            step = protocol === "nfs" ? 0 : 1
            return
        }
        if (protocol === "nfs" && step === 2) {
            step = 0
            controller.startDiscovery()
            return
        }
        if (step > 0) {
            step = step - 1
            if (step === 0) {
                controller.startDiscovery()
            }
        }
    }

    onClosed: {
        password = ""
        showPassword = false
        controller.stopDiscovery()
    }

    Connections {
        target: root.controller
        function onApplyFinished(ok, errMsg) {
            if (!root.visible) {
                return
            }
            if (ok) {
                root.close()
            } else {
                root.errorText = errMsg
            }
        }
        function onConnectionTestFinished(res) {
            if (!root.visible) {
                return
            }
            root.testResult = res
            if (res.ok && res.shares) {
                root.discoveredShares = res.shares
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

        // Top titlebar + 5-step stepper
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 92
            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.08)

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 12
                    Layout.topMargin: 10
                    Layout.bottomMargin: 8

                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.editMode
                            ? i18n("Edit Share — %1", root.activeDraft().displayName)
                            : i18n("Add Network Share")
                        textFormat: Text.PlainText
                        font.weight: Font.DemiBold
                        font.pixelSize: 14
                    }

                    Controls.ToolButton {
                        icon.name: "dialog-close"
                        onClicked: root.close()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 24
                    Layout.rightMargin: 24
                    Layout.bottomMargin: 12
                    spacing: 0

                    Repeater {
                        model: [
                            i18n("Server"),
                            i18n("Sign in"),
                            i18n("Shares"),
                            i18n("Options"),
                            i18n("Review")
                        ]

                        delegate: RowLayout {
                            required property int index
                            required property string modelData
                            readonly property bool isDone: index < root.step
                            readonly property bool isCurrent: index === root.step

                            Layout.fillWidth: index < 4
                            spacing: 8

                            Rectangle {
                                implicitWidth: 24
                                implicitHeight: 24
                                radius: 12
                                color: isCurrent
                                    ? Kirigami.Theme.highlightColor
                                    : (isDone
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.18)
                                        : "transparent")
                                border.width: 1.5
                                border.color: (isCurrent || isDone)
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.25)

                                Controls.Label {
                                    anchors.centerIn: parent
                                    text: isDone ? "✓" : String(index + 1)
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    color: isCurrent
                                        ? Kirigami.Theme.highlightedTextColor
                                        : (isDone ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor)
                                }
                            }

                            Controls.Label {
                                text: modelData
                                font.pixelSize: 12
                                font.weight: isCurrent ? Font.DemiBold : Font.Normal
                                color: isCurrent ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                            }

                            Rectangle {
                                visible: index < 4
                                Layout.fillWidth: true
                                Layout.leftMargin: 6
                                Layout.rightMargin: 10
                                implicitHeight: 2
                                radius: 1
                                color: isDone
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)
                            }
                        }
                    }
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

        // Inline error bar
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            Layout.topMargin: visible ? 12 : 0
            visible: root.errorText.length > 0
            text: root.errorText
            type: Kirigami.MessageType.Error
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) {
                    root.errorText = ""
                }
            }
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            StackLayout {
                width: parent.width
                currentIndex: root.step

                // ===== STEP 1: SERVER (Mockup 2) =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 14

                        // Protocol selector (SMB/CIFS, NFSv4, SSHFS/SFTP)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Controls.Label {
                                text: i18n("Protocol:")
                                font.weight: Font.Medium
                            }

                            Repeater {
                                model: [
                                    { id: "cifs", label: i18n("SMB / CIFS") },
                                    { id: "nfs", label: i18n("NFSv4") },
                                    { id: "sshfs", label: i18n("SSHFS / SFTP") }
                                ]
                                delegate: Controls.Button {
                                    required property var modelData
                                    checkable: true
                                    checked: root.protocol === modelData.id
                                    text: modelData.label
                                    onClicked: root.protocol = modelData.id
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }

                        ColumnLayout {
                            spacing: 2
                            Kirigami.Heading { text: i18n("Find the server"); level: 2; font.weight: Font.DemiBold }
                            Controls.Label {
                                text: i18n("Pick a server found on your network, or type its address.")
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Controls.Label { text: i18n("Server address"); font.weight: Font.Medium }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Controls.TextField {
                                    Layout.fillWidth: true
                                    placeholderText: i18n("nas.local, 192.168.1.20, or smb://server/share")
                                    text: root.serverInput
                                    onTextChanged: root.serverInput = text
                                    onAccepted: {
                                        if (root.canAdvance()) {
                                            root.goNext()
                                        }
                                    }
                                }

                                Controls.Button {
                                    text: i18n("Connect")
                                    enabled: root.serverInput.trim().length > 0
                                    onClicked: root.goNext()
                                }
                            }
                        }

                        // Discovery header
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            spacing: 8

                            Controls.Label {
                                text: i18n("Found on your network")
                                font.weight: Font.DemiBold
                            }

                            Controls.BusyIndicator {
                                visible: root.controller.discoveryModel.searching
                                running: visible
                                implicitWidth: 16
                                implicitHeight: 16
                            }

                            Controls.Label {
                                visible: root.controller.discoveryModel.searching
                                text: i18n("Still looking…")
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                            }

                            Item { Layout.fillWidth: true }

                            Controls.Label {
                                text: "mDNS · WS-Discovery"
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                            }

                            Controls.ToolButton {
                                icon.name: "view-refresh"
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: i18n("Scan network again")
                                onClicked: root.controller.startDiscovery()
                            }
                        }

                        // Discovered servers list
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: Math.max(88, discoveredCol.implicitHeight)
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)
                            clip: true

                            ColumnLayout {
                                id: discoveredCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                spacing: 0

                                Repeater {
                                    model: root.controller.discoveryModel

                                    delegate: Rectangle {
                                        required property int index
                                        required property string displayName
                                        required property string hostName
                                        required property string ipAddress
                                        required property string preferredAddress
                                        required property string hint
                                        required property bool viaMdns
                                        required property bool viaWsd

                                        readonly property bool selected: root.serverInput.trim() === preferredAddress

                                        Layout.fillWidth: true
                                        implicitHeight: 62
                                        color: selected
                                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                      Kirigami.Theme.highlightColor.g,
                                                      Kirigami.Theme.highlightColor.b, 0.16)
                                            : "transparent"

                                        Rectangle {
                                            visible: selected
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: 3
                                            color: Kirigami.Theme.highlightColor
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            onClicked: root.serverInput = preferredAddress
                                            onDoubleClicked: {
                                                root.serverInput = preferredAddress
                                                root.goNext()
                                            }
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 14
                                            anchors.rightMargin: 14
                                            spacing: 12

                                            Rectangle {
                                                implicitWidth: 38
                                                implicitHeight: 38
                                                radius: 9
                                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                               Kirigami.Theme.highlightColor.g,
                                                               Kirigami.Theme.highlightColor.b, 0.16)

                                                Kirigami.Icon {
                                                    anchors.centerIn: parent
                                                    width: 20
                                                    height: 20
                                                    source: "network-server-symbolic"
                                                    color: Kirigami.Theme.highlightColor
                                                }
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2

                                                Controls.Label {
                                                    text: displayName
                                                    textFormat: Text.PlainText
                                                    font.weight: Font.DemiBold
                                                }

                                                Controls.Label {
                                                    font.pixelSize: 12
                                                    color: Kirigami.Theme.disabledTextColor
                                                    text: {
                                                        var parts = []
                                                        if (hostName.length > 0) parts.push(hostName)
                                                        if (ipAddress.length > 0 && ipAddress !== hostName) parts.push(ipAddress)
                                                        if (hint.length > 0 && hint !== "NAS") parts.push(hint)
                                                        return parts.join(" · ")
                                                    }
                                                    textFormat: Text.PlainText
                                                }
                                            }

                                            // Protocol tags matching Mockup 2
                                            RowLayout {
                                                spacing: 6

                                                Rectangle {
                                                    visible: hint === "NAS"
                                                    radius: 4
                                                    implicitHeight: 20
                                                    implicitWidth: nasLbl.implicitWidth + 12
                                                    color: "transparent"
                                                    border.width: 1
                                                    border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                                          Kirigami.Theme.highlightColor.g,
                                                                          Kirigami.Theme.highlightColor.b, 0.55)
                                                    Controls.Label {
                                                        id: nasLbl
                                                        anchors.centerIn: parent
                                                        text: "NAS"
                                                        font.pixelSize: 11
                                                        color: Kirigami.Theme.highlightColor
                                                    }
                                                }

                                                Rectangle {
                                                    visible: viaMdns
                                                    radius: 4
                                                    implicitHeight: 20
                                                    implicitWidth: mdnsLbl.implicitWidth + 12
                                                    color: "transparent"
                                                    border.width: 1
                                                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                                          Kirigami.Theme.textColor.g,
                                                                          Kirigami.Theme.textColor.b, 0.18)
                                                    Controls.Label {
                                                        id: mdnsLbl
                                                        anchors.centerIn: parent
                                                        text: "mDNS"
                                                        font.pixelSize: 11
                                                        color: Kirigami.Theme.disabledTextColor
                                                    }
                                                }

                                                Rectangle {
                                                    visible: viaWsd
                                                    radius: 4
                                                    implicitHeight: 20
                                                    implicitWidth: wsdLbl.implicitWidth + 12
                                                    color: "transparent"
                                                    border.width: 1
                                                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                                          Kirigami.Theme.textColor.g,
                                                                          Kirigami.Theme.textColor.b, 0.18)
                                                    Controls.Label {
                                                        id: wsdLbl
                                                        anchors.centerIn: parent
                                                        text: "WS-Discovery"
                                                        font.pixelSize: 11
                                                        color: Kirigami.Theme.disabledTextColor
                                                    }
                                                }
                                            }
                                        }

                                        Rectangle {
                                            visible: index < root.controller.discoveryModel.count - 1
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            height: 1
                                            color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                           Kirigami.Theme.textColor.g,
                                                           Kirigami.Theme.textColor.b, 0.1)
                                        }
                                    }
                                }

                                Controls.Label {
                                    visible: root.controller.discoveryModel.count === 0
                                    Layout.fillWidth: true
                                    Layout.margins: 24
                                    horizontalAlignment: Text.AlignHCenter
                                    color: Kirigami.Theme.disabledTextColor
                                    text: root.controller.discoveryModel.searching
                                        ? i18n("Listening for SMB servers on your local network…")
                                        : i18n("No servers announced themselves. You can always type a hostname or IP address above.")
                                }
                            }
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Don't see your server? Some devices don't announce themselves — typing the name or IP always works.")
                        }
                    }
                }

                // ===== STEP 2: SIGN IN + TEST CONNECTION (Mockup 3) =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 16

                        ColumnLayout {
                            spacing: 2
                            Kirigami.Heading {
                                text: i18n("Sign in to %1", root.serverHost)
                                textFormat: Text.PlainText
                                level: 2
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                text: i18n("Use the account set up on the NAS or Windows PC for this share.")
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: guestRow.implicitHeight + 24
                                radius: 8
                                color: root.authKind === "guest"
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                              Kirigami.Theme.highlightColor.g,
                                              Kirigami.Theme.highlightColor.b, 0.14)
                                    : Kirigami.Theme.alternateBackgroundColor
                                border.width: 1
                                border.color: root.authKind === "guest"
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)

                                MouseArea { anchors.fill: parent; onClicked: root.authKind = "guest" }

                                RowLayout {
                                    id: guestRow
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 10
                                    Controls.RadioButton {
                                        checked: root.authKind === "guest"
                                        onClicked: root.authKind = "guest"
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Controls.Label { text: i18n("Guest"); font.weight: Font.DemiBold }
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            text: i18n("No account. Only works if the share allows guests.")
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: acctRow.implicitHeight + 24
                                radius: 8
                                color: root.authKind === "password"
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                              Kirigami.Theme.highlightColor.g,
                                              Kirigami.Theme.highlightColor.b, 0.14)
                                    : Kirigami.Theme.alternateBackgroundColor
                                border.width: 1
                                border.color: root.authKind === "password"
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)

                                MouseArea { anchors.fill: parent; onClicked: root.authKind = "password" }

                                RowLayout {
                                    id: acctRow
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 10
                                    Controls.RadioButton {
                                        checked: root.authKind === "password"
                                        onClicked: root.authKind = "password"
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Controls.Label { text: i18n("Account"); font.weight: Font.DemiBold }
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            text: i18n("Username and password on the server.")
                                        }
                                    }
                                }
                            }
                        }

                        RowLayout {
                            visible: root.authKind === "password"
                            Layout.fillWidth: true
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Controls.Label { text: i18n("Username"); font.weight: Font.Medium }
                                Controls.TextField {
                                    Layout.fillWidth: true
                                    placeholderText: i18n("media-user")
                                    text: root.username
                                    onTextChanged: root.username = text
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Controls.Label { text: i18n("Password"); font.weight: Font.Medium }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    Controls.TextField {
                                        Layout.fillWidth: true
                                        echoMode: root.showPassword ? TextInput.Normal : TextInput.Password
                                        placeholderText: i18n("Enter server password")
                                        text: root.password
                                        onTextChanged: {
                                            root.password = text
                                            // Nothing typed while editing means: keep the saved password
                                            root.updateCredentials = !root.editMode || text.length > 0
                                        }
                                    }
                                    Controls.ToolButton {
                                        icon.name: root.showPassword ? "view-hidden" : "view-visible"
                                        onClicked: root.showPassword = !root.showPassword
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            visible: root.authKind === "password"
                            Layout.preferredWidth: 360
                            spacing: 5
                            Controls.Label { text: i18n("Domain / workgroup (optional)"); font.weight: Font.Medium }
                            Controls.TextField {
                                Layout.fillWidth: true
                                placeholderText: "WORKGROUP"
                                text: root.domain
                                onTextChanged: root.domain = text
                            }
                            Controls.Label {
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("Leave blank unless the server is part of a Windows domain.")
                            }
                        }

                        Rectangle {
                            visible: root.authKind === "password"
                            Layout.fillWidth: true
                            implicitHeight: lockNoteCol.implicitHeight + 24
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: root.encryptCredentials
                                ? Qt.rgba(Kirigami.Theme.positiveTextColor.r,
                                          Kirigami.Theme.positiveTextColor.g,
                                          Kirigami.Theme.positiveTextColor.b, 0.45)
                                : Qt.rgba(Kirigami.Theme.highlightColor.r,
                                          Kirigami.Theme.highlightColor.g,
                                          Kirigami.Theme.highlightColor.b, 0.35)

                            ColumnLayout {
                                id: lockNoteCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 8

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Encrypt credentials on disk (AES-256-GCM)")
                                    summary: {
                                        if (!root.controller || !root.controller.systemdCredsAvailable) {
                                            return i18n("systemd-creds is unavailable on this system; credentials will be stored in a root-only 0600 file.")
                                        }
                                        if (root.encryptCredentials) {
                                            return root.controller.tpm2Available
                                                ? i18n("Encrypted with AES-256-GCM bound to your TPM2 chip + host key. Plaintext never touches disk and still works at startup and automount.")
                                                : i18n("Encrypted with AES-256-GCM bound to this PC's systemd host key. Plaintext never touches disk and still works at startup and automount.")
                                        }
                                        return i18n("Stored in a standard root-only 0600 file under /etc/plasmaqol/credentials/. Readable only by root.")
                                    }
                                    technicalName: root.encryptCredentials ? "systemd-creds · AES-256-GCM" : "mode 0600"
                                    detailedHelp: i18n("When enabled, plasmaqol-helper pipes your credentials directly into systemd-creds encrypt (AES-256-GCM) so plaintext never writes to disk. Systemd decrypts them on demand into an unswappable RAM-only /run/credentials/ mount strictly while mounting. Note: resetting your motherboard TPM or moving the disk to another PC requires re-entering the share password.")

                                    Controls.Switch {
                                        enabled: root.controller && root.controller.systemdCredsAvailable
                                        checked: root.encryptCredentials
                                        onToggled: root.encryptCredentials = checked
                                    }
                                }
                            }
                        }

                        // Test connection button + live result banner (matching Mockup 3)
                        RowLayout {
                            visible: root.protocol === "cifs" // The test asks the server for its SMB shares
                            Layout.fillWidth: true
                            spacing: 12

                            Controls.Button {
                                text: root.controller.probeBusy ? i18n("Testing…") : i18n("Test connection")
                                icon.name: "network-connect"
                                enabled: !root.controller.probeBusy && root.canAdvance()
                                onClicked: root.runConnectionTest()
                            }

                            Controls.BusyIndicator {
                                visible: root.controller.probeBusy
                                running: visible
                                implicitWidth: 20
                                implicitHeight: 20
                            }

                            Rectangle {
                                visible: root.testResult !== null && !root.controller.probeBusy
                                Layout.fillWidth: true
                                implicitHeight: testBannerLbl.implicitHeight + 16
                                radius: 6
                                readonly property bool ok: root.testResult && !!root.testResult.ok
                                color: ok
                                    ? Qt.rgba(Kirigami.Theme.positiveTextColor.r,
                                              Kirigami.Theme.positiveTextColor.g,
                                              Kirigami.Theme.positiveTextColor.b, 0.16)
                                    : Qt.rgba(Kirigami.Theme.negativeTextColor.r,
                                              Kirigami.Theme.negativeTextColor.g,
                                              Kirigami.Theme.negativeTextColor.b, 0.16)
                                border.width: 1
                                border.color: ok ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.negativeTextColor

                                Controls.Label {
                                    id: testBannerLbl
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    text: {
                                        if (!root.testResult) return ""
                                        if (root.testResult.ok) {
                                            var parts = [root.testResult.dialect || "SMB"]
                                            if (root.testResult.signingKnown) {
                                                parts.push(root.testResult.signingOn ? i18n("signing on") : i18n("signing optional"))
                                            }
                                            parts.push(i18np("1 share visible", "%1 shares visible", root.testResult.visibleShareCount || 0))
                                            return i18n("✓  Connected. %1", parts.join(" · "))
                                        }
                                        return "✕  " + (root.testResult.errorMessage || i18n("Connection failed."))
                                    }
                                }
                            }
                        }
                    }
                }

                // ===== STEP 3: CHOOSE SHARES (Mockup 4) =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 14

                        RowLayout {
                            Layout.fillWidth: true

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Kirigami.Heading {
                                    text: i18n("Choose shares on %1", root.serverHost)
                                    textFormat: Text.PlainText
                                    level: 2
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    text: i18n("Tick the folders you want on this PC.")
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }

                            Controls.Label {
                                text: i18n("Show hidden ($) shares")
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                            }
                            Controls.Switch {
                                checked: root.showHiddenShares
                                onToggled: root.showHiddenShares = checked
                            }
                        }

                        // Loading indicator while smbclient lists shares
                        RowLayout {
                            visible: root.controller.probeBusy
                            spacing: 8
                            Controls.BusyIndicator { running: true; implicitWidth: 20; implicitHeight: 20 }
                            Controls.Label {
                                text: i18n("Listing shares on %1…", root.serverHost)
                                textFormat: Text.PlainText
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        // Discovered share checklist
                        Rectangle {
                            visible: root.discoveredShares.length > 0
                            Layout.fillWidth: true
                            implicitHeight: sharesCheckCol.implicitHeight
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)
                            clip: true

                            ColumnLayout {
                                id: sharesCheckCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                spacing: 0

                                Repeater {
                                    model: root.discoveredShares

                                    delegate: Rectangle {
                                        required property int index
                                        required property var modelData
                                        readonly property bool shouldShow: !modelData.isHidden || root.showHiddenShares
                                        readonly property bool alreadyAdded: root.controller.isShareAlreadyAdded(
                                                                               root.serverHost, modelData.name)
                                        readonly property bool isChecked: root.selectedShareNames.indexOf(modelData.name) >= 0

                                        visible: shouldShow
                                        Layout.fillWidth: true
                                        implicitHeight: shouldShow ? 58 : 0
                                        opacity: alreadyAdded ? 0.55 : 1.0
                                        color: isChecked
                                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                      Kirigami.Theme.highlightColor.g,
                                                      Kirigami.Theme.highlightColor.b, 0.12)
                                            : "transparent"

                                        MouseArea {
                                            anchors.fill: parent
                                            enabled: !alreadyAdded
                                            onClicked: root.toggleShareSelection(modelData.name)
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 14
                                            anchors.rightMargin: 14
                                            spacing: 12

                                            Controls.CheckBox {
                                                enabled: !alreadyAdded
                                                checked: isChecked
                                                onToggled: root.toggleShareSelection(modelData.name)
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2

                                                Controls.Label {
                                                    text: modelData.name
                                                    textFormat: Text.PlainText
                                                    font.weight: Font.DemiBold
                                                }

                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    font.pixelSize: 12
                                                    color: Kirigami.Theme.disabledTextColor
                                                    text: alreadyAdded
                                                        ? root.controller.existingShareLabel(root.serverHost, modelData.name)
                                                        : (modelData.comment && modelData.comment.length > 0
                                                            ? "\"" + modelData.comment + "\""
                                                            : "//" + root.serverHost + "/" + modelData.name)
                                                    textFormat: Text.PlainText
                                                }
                                            }

                                            Rectangle {
                                                visible: alreadyAdded
                                                radius: 4
                                                implicitHeight: 20
                                                implicitWidth: addedLbl.implicitWidth + 12
                                                color: "transparent"
                                                border.width: 1
                                                border.color: Kirigami.Theme.highlightColor
                                                Controls.Label {
                                                    id: addedLbl
                                                    anchors.centerIn: parent
                                                    text: i18n("Added")
                                                    font.pixelSize: 11
                                                    color: Kirigami.Theme.highlightColor
                                                }
                                            }
                                        }

                                        Rectangle {
                                            visible: index < root.discoveredShares.length - 1
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            height: 1
                                            color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                           Kirigami.Theme.textColor.g,
                                                           Kirigami.Theme.textColor.b, 0.1)
                                        }
                                    }
                                }
                            }
                        }

                        // Multi-share helper note (Mockup 4)
                        Controls.Label {
                            visible: root.selectedShareNames.length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18np("1 share selected. You can configure its options on the next step.",
                                        "%1 shares selected. Each gets its own protected credential file and customizable options on the next step.",
                                        root.selectedShareNames.length)
                        }

                        // Manual share entry fallback (for non-browseable shares)
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            spacing: 5
                            Controls.Label {
                                text: root.discoveredShares.length > 0
                                    ? i18n("Or enter an unlisted share name manually")
                                    : i18n("Share name")
                                font.weight: Font.Medium
                            }
                            Controls.TextField {
                                Layout.fillWidth: true
                                placeholderText: i18n("e.g. media, photos, backups")
                                text: root.manualShareName
                                onTextChanged: root.manualShareName = text
                            }
                        }
                    }
                }

                // ===== STEP 4: OPTIONS (Mockup 5, with multi-share segmented tabs) =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 14

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Kirigami.Heading {
                                text: i18n("Options")
                                level: 2
                                font.weight: Font.DemiBold
                            }

                            // Per-share tab switcher when multiple shares selected
                            RowLayout {
                                visible: root.optionDrafts.length > 1
                                spacing: 4

                                Repeater {
                                    model: root.optionDrafts
                                    delegate: Controls.Button {
                                        required property int index
                                        required property var modelData
                                        text: modelData.shareName
                                        checkable: true
                                        checked: root.activeDraftIndex === index
                                        onClicked: root.activeDraftIndex = index
                                    }
                                }
                            }

                            Item { Layout.fillWidth: true }

                            RowLayout {
                                visible: root.optionDrafts.length > 1
                                spacing: 6
                                Controls.Label {
                                    text: i18n("Same options for all")
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Switch {
                                    checked: root.sameOptionsForAll
                                    onToggled: root.sameOptionsForAll = checked
                                }
                            }
                        }

                        // Group 1: Where it shows up
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: whereCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: whereCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Controls.Label {
                                    text: i18n("WHERE IT SHOWS UP")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.7
                                    color: Kirigami.Theme.disabledTextColor
                                }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Display name")
                                    summary: i18n("Friendly label shown in PlasmaQoL and Dolphin Places.")
                                    Controls.TextField {
                                        Layout.preferredWidth: 250
                                        text: root.activeDraft().displayName
                                        onTextEdited: root.updateDraftField("displayName", text)
                                    }
                                }

                                Kirigami.Separator { Layout.fillWidth: true }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Mount point")
                                    summary: i18n("On Bazzite /mnt is a shortcut to /var/mnt, so the real path is used. The folder is created for you.")
                                    detailedHelp: i18n("systemd mount units require a real directory path without symlinks. Because /mnt is a symlink to /var/mnt on Fedora Atomic / Bazzite, PlasmaQoL automatically converts /mnt/... to /var/mnt/.... Default: /var/mnt/<share>.")
                                    Controls.TextField {
                                        Layout.preferredWidth: 250
                                        text: root.activeDraft().mountPoint
                                        onTextEdited: root.updateDraftField("mountPoint", text)
                                    }
                                }

                                Kirigami.InlineMessage {
                                    readonly property string warnMsg: root.controller.checkMountPointWarning(
                                                                          root.activeDraft().mountPoint,
                                                                          root.editingShareId)
                                    Layout.fillWidth: true
                                    visible: warnMsg.length > 0
                                    type: Kirigami.MessageType.Warning
                                    text: warnMsg
                                }

                                Kirigami.Separator { Layout.fillWidth: true }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Add to Dolphin's Places")
                                    summary: i18n("Puts a shortcut in Dolphin's sidebar under Places so you can open it in one click without remembering the path.")
                                    Controls.Switch {
                                        checked: !!root.activeDraft().addToPlaces
                                        onToggled: root.updateDraftField("addToPlaces", checked)
                                    }
                                }
                            }
                        }

                        // Group 2: When to mount
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: whenCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: whenCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 10

                                Controls.Label {
                                    text: i18n("WHEN TO MOUNT")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.7
                                    color: Kirigami.Theme.disabledTextColor
                                }

                                // Automount
                                Rectangle {
                                    readonly property bool isSel: root.activeDraft().mode === "automount"
                                    Layout.fillWidth: true
                                    implicitHeight: autoRow.implicitHeight + 20
                                    radius: 7
                                    color: isSel
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.13)
                                        : "transparent"
                                    border.width: 1
                                    border.color: isSel
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                                    MouseArea { anchors.fill: parent; onClicked: root.updateDraftField("mode", "automount") }

                                    RowLayout {
                                        id: autoRow
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 10

                                        Controls.RadioButton {
                                            Layout.alignment: Qt.AlignTop
                                            checked: root.activeDraft().mode === "automount"
                                            onClicked: root.updateDraftField("mode", "automount")
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            RowLayout {
                                                spacing: 8
                                                Controls.Label { text: i18n("When first opened"); font.weight: Font.DemiBold }
                                                Controls.Label { text: i18n("Recommended"); font.pixelSize: 11; color: Kirigami.Theme.highlightColor }
                                                Controls.Label { text: "systemd automount"; font.pixelSize: 11; color: Kirigami.Theme.disabledTextColor }
                                            }
                                            Controls.Label {
                                                Layout.fillWidth: true
                                                wrapMode: Text.WordWrap
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                                text: i18n("Mounts the moment anything opens the folder. Doesn't slow down startup and doesn't wake a sleeping NAS until you need it.")
                                            }
                                            RowLayout {
                                                visible: root.activeDraft().mode === "automount"
                                                Layout.topMargin: 4
                                                spacing: 8
                                                Controls.Label { text: i18n("Unmount after"); font.pixelSize: 12 }
                                                Controls.ComboBox {
                                                    model: [
                                                        { label: i18n("5 minutes idle"), secs: 300 },
                                                        { label: i18n("10 minutes idle"), secs: 600 },
                                                        { label: i18n("30 minutes idle"), secs: 1800 },
                                                        { label: i18n("1 hour idle"), secs: 3600 },
                                                        { label: i18n("Never"), secs: 0 }
                                                    ]
                                                    textRole: "label"
                                                    currentIndex: {
                                                        var s = root.activeDraft().idleTimeoutSec
                                                        for (var i = 0; i < model.length; ++i) {
                                                            if (model[i].secs === s) return i
                                                        }
                                                        return 1
                                                    }
                                                    onActivated: function(idx) { root.updateDraftField("idleTimeoutSec", model[idx].secs) }
                                                }
                                            }
                                        }
                                    }
                                }

                                // Boot
                                Rectangle {
                                    readonly property bool isSel: root.activeDraft().mode === "boot"
                                    Layout.fillWidth: true
                                    implicitHeight: bootRow.implicitHeight + 20
                                    radius: 7
                                    color: isSel
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.13)
                                        : "transparent"
                                    border.width: 1
                                    border.color: isSel
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                                    MouseArea { anchors.fill: parent; onClicked: root.updateDraftField("mode", "boot") }

                                    RowLayout {
                                        id: bootRow
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 10
                                        Controls.RadioButton {
                                            Layout.alignment: Qt.AlignTop
                                            checked: root.activeDraft().mode === "boot"
                                            onClicked: root.updateDraftField("mode", "boot")
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3
                                            RowLayout {
                                                spacing: 8
                                                Controls.Label { text: i18n("At startup"); font.weight: Font.DemiBold }
                                                Controls.Label { text: "WantedBy=remote-fs.target · nofail"; font.pixelSize: 11; color: Kirigami.Theme.disabledTextColor }
                                            }
                                            Controls.Label {
                                                Layout.fillWidth: true
                                                wrapMode: Text.WordWrap
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                                text: i18n("Always mounted after boot. Best for Steam libraries, media servers, or sync tools. Uses nofail so startup won't hang if the server is offline.")
                                            }
                                        }
                                    }
                                }

                                // Manual
                                Rectangle {
                                    readonly property bool isSel: root.activeDraft().mode === "manual"
                                    Layout.fillWidth: true
                                    implicitHeight: manualRow.implicitHeight + 20
                                    radius: 7
                                    color: isSel
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.13)
                                        : "transparent"
                                    border.width: 1
                                    border.color: isSel
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                                    MouseArea { anchors.fill: parent; onClicked: root.updateDraftField("mode", "manual") }

                                    RowLayout {
                                        id: manualRow
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 10
                                        Controls.RadioButton {
                                            Layout.alignment: Qt.AlignTop
                                            checked: root.activeDraft().mode === "manual"
                                            onClicked: root.updateDraftField("mode", "manual")
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3
                                            Controls.Label { text: i18n("Only when I click Mount"); font.weight: Font.DemiBold }
                                            Controls.Label {
                                                Layout.fillWidth: true
                                                wrapMode: Text.WordWrap
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                                text: i18n("Never mounts automatically. Best for shares you rarely use or that only exist on certain networks.")
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Group 3: Access
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: accessCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: accessCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Controls.Label {
                                    text: i18n("ACCESS")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.7
                                    color: Kirigami.Theme.disabledTextColor
                                }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Files owned by")
                                    summary: i18n("Everything on the share appears owned by you so you can edit without sudo. The server still enforces its own permissions.")
                                    technicalName: "uid=" + root.controller.currentUid + " gid=" + root.controller.currentGid
                                    detailedHelp: i18n("SMB doesn't map Linux UIDs directly unless POSIX extensions are negotiated. Setting uid=%1,gid=%2 makes mounted files locally writable by your account without needing root.", root.controller.currentUid, root.controller.currentGid)
                                    Controls.Label {
                                        text: i18n("You (uid %1)", root.controller.currentUid)
                                        font.weight: Font.Medium
                                    }
                                }

                                Kirigami.Separator { Layout.fillWidth: true }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Read-only")
                                    summary: i18n("Protects the share from accidental changes or deletes on this PC. Good for archives and backups.")
                                    technicalName: "ro"
                                    Controls.Switch {
                                        checked: !!root.activeDraft().readOnly
                                        onToggled: root.updateDraftField("readOnly", checked)
                                    }
                                }
                            }
                        }

                        // Group 4: Collapsible Advanced
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: advCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: advCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Controls.AbstractButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 24
                                    onClicked: root.advancedExpanded = !root.advancedExpanded
                                    contentItem: RowLayout {
                                        spacing: 8
                                        Kirigami.Icon {
                                            source: root.advancedExpanded ? "arrow-down" : "arrow-right"
                                            implicitWidth: 14
                                            implicitHeight: 14
                                            color: Kirigami.Theme.disabledTextColor
                                        }
                                        Controls.Label {
                                            text: i18n("ADVANCED")
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 0.7
                                            color: Kirigami.Theme.disabledTextColor
                                        }
                                        Item { Layout.fillWidth: true }
                                    }
                                }

                                ColumnLayout {
                                    visible: root.advancedExpanded
                                    Layout.fillWidth: true
                                    spacing: 12

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("SMB version")
                                        summary: i18n("Auto negotiates the newest version both sides support (usually 3.1.1). Pick 3.0 / 2.1 only for older servers.")
                                        technicalName: "vers="
                                        detailedHelp: i18n("SMB 3.1.1 offers the strongest security and performance. SMB 1.0 is legacy and insecure — use it only on very old NAS appliances.")
                                        Controls.ComboBox {
                                            model: ["auto", "3.1.1", "3.0", "2.1", "1.0"]
                                            currentIndex: Math.max(0, model.indexOf(root.activeDraft().vers || "auto"))
                                            onActivated: function(idx) { root.updateDraftField("vers", model[idx]) }
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Encrypt traffic")
                                        summary: i18n("Encrypts all SMB traffic on the wire. Worth it on untrusted networks; costs some throughput on fast LANs. Requires SMB 3.")
                                        technicalName: "seal"
                                        Controls.Switch {
                                            checked: !!root.activeDraft().seal
                                            onToggled: root.updateDraftField("seal", checked)
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Cache mode")
                                        summary: i18n("Strict (default) is always safe. Loose is faster for read-heavy libraries but can show stale files. None disables caching.")
                                        technicalName: "cache="
                                        Controls.ComboBox {
                                            model: ["strict", "loose", "none"]
                                            currentIndex: Math.max(0, model.indexOf(root.activeDraft().cache || "strict"))
                                            onActivated: function(idx) { root.updateDraftField("cache", model[idx]) }
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Disable file locking")
                                        summary: i18n("Fixes Wine/Proton games and SQLite apps that fail with byte-range lock errors. Trade-off: two PCs can overwrite each other's edits.")
                                        technicalName: "nobrl"
                                        Controls.Switch {
                                            checked: !!root.activeDraft().nobrl
                                            onToggled: root.updateDraftField("nobrl", checked)
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Client-generated inode numbers")
                                        summary: i18n("Helps apps that fail with 64-bit server inode numbers or stale inode warnings.")
                                        technicalName: "noserverino"
                                        Controls.Switch {
                                            checked: !!root.activeDraft().noserverino
                                            onToggled: root.updateDraftField("noserverino", checked)
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Minshall+French symlinks")
                                        summary: i18n("Allows creating Linux symbolic links on shares hosted by Windows or servers without POSIX extensions.")
                                        technicalName: "mfsymlinks"
                                        Controls.Switch {
                                            checked: !!root.activeDraft().mfsymlinks
                                            onToggled: root.updateDraftField("mfsymlinks", checked)
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Extra mount options")
                                        summary: i18n("Comma-separated mount.cifs options checked against an allowlist before saving.")
                                        Controls.TextField {
                                            Layout.preferredWidth: 250
                                            placeholderText: "e.g. soft,actimeo=30"
                                            text: root.activeDraft().extraOptions || ""
                                            onTextEdited: root.updateDraftField("extraOptions", text)
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Wake-on-LAN MAC address")
                                        summary: i18n("Optional server MAC address (AA:BB:CC:DD:EE:FF). Lets PlasmaQoL wake a sleeping NAS before mounting.")
                                        technicalName: "WoL UDP :9"
                                        detailedHelp: i18n("When set, clicking Mount on an offline server sends a Wake-on-LAN magic packet to this MAC address, waits for its file sharing to come online, and then mounts automatically.")
                                        Controls.TextField {
                                            Layout.preferredWidth: 210
                                            placeholderText: "AA:BB:CC:DD:EE:FF"
                                            text: root.activeDraft().wolMac || ""
                                            onTextEdited: root.updateDraftField("wolMac", text)
                                        }
                                    }

                                    OptionHelpRow {
                                        visible: (root.activeDraft().wolMac || "").trim().length > 0
                                        Layout.fillWidth: true
                                        label: i18n("Wake wait timeout")
                                        summary: i18n("How long to wait for the server to boot and answer after sending the Wake-on-LAN packet.")
                                        Controls.SpinBox {
                                            from: 5
                                            to: 120
                                            stepSize: 5
                                            value: root.activeDraft().wolWaitSec || 30
                                            textFromValue: function(val) { return i18n("%1 sec", val) }
                                            onValueModified: root.updateDraftField("wolWaitSec", value)
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        OptionHelpRow {
                                            Layout.fillWidth: true
                                            label: i18n("Trusted networks (Network-aware mounting)")
                                            summary: i18n("Leave all unchecked to allow any network. Check specific Ethernet or Wi-Fi networks so this share pauses automatically on public Wi-Fi.")
                                            technicalName: "NetworkManager D-Bus"
                                            detailedHelp: i18n("When one or more networks are selected, PlasmaQoL only mounts this share while connected to a checked network profile. On untrusted networks it stays paused instead of timing out or showing mount errors.")
                                            Controls.Label {
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                                text: {
                                                    var list = root.activeDraft().allowedNetworks || []
                                                    return list.length === 0
                                                        ? i18n("Any network")
                                                        : i18np("1 network selected", "%1 networks selected", list.length)
                                                }
                                            }
                                        }

                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            Repeater {
                                                model: root.controller ? root.controller.networkProfiles : []

                                                delegate: Controls.CheckBox {
                                                    required property var modelData
                                                    readonly property string ruleKey: modelData.uuid || modelData.name
                                                    checked: {
                                                        var list = root.activeDraft().allowedNetworks || []
                                                        return list.indexOf(ruleKey) !== -1 || list.indexOf(modelData.name) !== -1
                                                    }
                                                    text: modelData.name + " (" + modelData.typeLabel + (modelData.active ? " · " + i18n("active") : "") + ")"
                                                    onToggled: {
                                                        var list = (root.activeDraft().allowedNetworks || []).slice()
                                                        var idxUuid = list.indexOf(ruleKey)
                                                        var idxName = list.indexOf(modelData.name)
                                                        if (checked) {
                                                            if (idxUuid === -1 && idxName === -1) {
                                                                list.push(ruleKey)
                                                            }
                                                        } else {
                                                            if (idxUuid !== -1) list.splice(idxUuid, 1)
                                                            idxName = list.indexOf(modelData.name)
                                                            if (idxName !== -1) list.splice(idxName, 1)
                                                        }
                                                        root.updateDraftField("allowedNetworks", list)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ===== STEP 5: REVIEW & APPLY (Mockup 6) =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 14

                        ColumnLayout {
                            spacing: 2
                            Kirigami.Heading {
                                text: root.editMode
                                    ? i18n("Ready to update %1", root.activeDraft().displayName)
                                    : i18np("Ready to add 1 share", "Ready to add %1 shares", root.optionDrafts.length)
                                textFormat: Text.PlainText
                                level: 2
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                text: i18n("Here is everything that will be written to your system.")
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: root.optionDrafts
                                delegate: Controls.Label {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: i18n("✓  %1 → %2 · %3%4",
                                               modelData.displayName || modelData.shareName,
                                               modelData.mountPoint,
                                               modelData.mode === "automount"
                                                   ? i18n("mounts when first opened")
                                                   : (modelData.mode === "boot" ? i18n("mounts at startup (nofail)")
                                                                                : i18n("manual mount")),
                                               modelData.addToPlaces ? i18n(" · in Dolphin Places") : "")
                                }
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: Kirigami.Theme.disabledTextColor
                                text: root.authKind === "guest"
                                    ? i18n("Guest sign-in (no credentials file needed)")
                                    : (root.updateCredentials
                                        ? i18n("Signed in as %1 · password saved root-only (0600)", root.username)
                                        : i18n("Keeping existing root-only credentials for %1", root.username))
                                textFormat: Text.PlainText
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 260
                            spacing: 12

                            Rectangle {
                                Layout.preferredWidth: 295
                                Layout.fillHeight: true
                                radius: 8
                                color: Kirigami.Theme.alternateBackgroundColor
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.14)

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 4

                                    Controls.Label {
                                        text: i18n("FILES TO BE WRITTEN")
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 0.7
                                        color: Kirigami.Theme.disabledTextColor
                                        Layout.leftMargin: 6
                                        Layout.topMargin: 2
                                        Layout.bottomMargin: 4
                                    }

                                    ListView {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        clip: true
                                        model: root.previewFiles
                                        spacing: 2

                                        delegate: Controls.AbstractButton {
                                            required property int index
                                            required property var modelData
                                            readonly property bool selected: root.selectedPreviewIndex === index

                                            width: ListView.view.width
                                            implicitHeight: 30
                                            onClicked: root.selectedPreviewIndex = index

                                            background: Rectangle {
                                                radius: 5
                                                color: selected
                                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                              Kirigami.Theme.highlightColor.g,
                                                              Kirigami.Theme.highlightColor.b, 0.18)
                                                    : "transparent"
                                            }

                                            contentItem: RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 8
                                                anchors.rightMargin: 8
                                                spacing: 6

                                                Controls.Label {
                                                    text: "+"
                                                    font.weight: Font.Bold
                                                    color: Kirigami.Theme.positiveTextColor
                                                }
                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    text: modelData.displayPath
                                                    textFormat: Text.PlainText
                                                    font.family: "monospace"
                                                    font.pixelSize: 12
                                                    elide: Text.ElideMiddle
                                                }
                                                Kirigami.Icon {
                                                    visible: !!modelData.isSecret
                                                    source: "object-locked"
                                                    implicitWidth: 14
                                                    implicitHeight: 14
                                                    color: Kirigami.Theme.disabledTextColor
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 8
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
                                        readOnly: true
                                        selectByMouse: true
                                        font.family: "monospace"
                                        font.pixelSize: 12
                                        background: null
                                        text: (root.previewFiles.length > root.selectedPreviewIndex)
                                            ? root.previewFiles[root.selectedPreviewIndex].content
                                            : ""
                                    }
                                }
                            }
                        }

                        RowLayout {
                            spacing: 10
                            Controls.Button {
                                flat: true
                                text: i18n("Copy as fstab line")
                                icon.name: "edit-copy"
                                onClicked: root.controller.copyToClipboard(
                                               root.controller.fstabLinesForDrafts(root.buildFinalDraftList()))
                            }
                            Controls.Button {
                                flat: true
                                text: i18n("Copy all files")
                                icon.name: "edit-copy"
                                onClicked: root.controller.copyToClipboard(
                                               root.controller.allFilesTextForDrafts(
                                                   root.buildFinalDraftList(),
                                                   root.updateCredentials && root.authKind === "password"))
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: safetyRow.implicitHeight + 18
                            radius: 7
                            color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                           Kirigami.Theme.highlightColor.g,
                                           Kirigami.Theme.highlightColor.b, 0.11)
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.35)

                            RowLayout {
                                id: safetyRow
                                anchors.fill: parent
                                anchors.margins: 9
                                spacing: 10

                                Kirigami.Icon {
                                    source: "documentinfo"
                                    implicitWidth: 16
                                    implicitHeight: 16
                                    color: Kirigami.Theme.highlightColor
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    text: i18n("You'll be asked for your password once. Existing files are backed up first, and if any step fails everything is rolled back.")
                                }
                            }
                        }
                    }
                }
            }
        }

        // Bottom wizard footer
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 56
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
                spacing: 8

                Controls.Button {
                    flat: true
                    text: i18n("Cancel")
                    enabled: !root.controller.busy
                    onClicked: root.close()
                }

                Item { Layout.fillWidth: true }

                Controls.Button {
                    text: i18n("Back")
                    enabled: !root.controller.busy && root.step > 0
                    onClicked: root.goBack()
                }

                Controls.AbstractButton {
                    id: nextApplyBtn
                    implicitHeight: 34
                    leftPadding: 16
                    rightPadding: 16
                    enabled: !root.controller.busy && root.canAdvance()
                    onClicked: root.goNext()

                    background: Rectangle {
                        radius: 6
                        opacity: nextApplyBtn.enabled ? 1.0 : 0.45
                        color: nextApplyBtn.down
                            ? Qt.darker(Kirigami.Theme.highlightColor, 1.15)
                            : (nextApplyBtn.hovered
                                ? Qt.lighter(Kirigami.Theme.highlightColor, 1.08)
                                : Kirigami.Theme.highlightColor)
                    }

                    contentItem: RowLayout {
                        spacing: 6
                        Kirigami.Icon {
                            visible: root.step === 4
                            source: "object-locked"
                            implicitWidth: 15
                            implicitHeight: 15
                            color: Kirigami.Theme.highlightedTextColor
                        }
                        Controls.Label {
                            text: root.step === 4
                                ? (root.controller.busy ? i18n("Applying…") : i18n("Apply"))
                                : i18n("Next")
                            font.weight: Font.DemiBold
                            color: Kirigami.Theme.highlightedTextColor
                        }
                    }
                }
            }
        }
    }
}
