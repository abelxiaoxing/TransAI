import QtQuick
import QtQuick.Controls

// In-window modal update dialog shown automatically when a new release is found
// on startup (or triggered from Settings). Clicking "Update Now" transitions
// directly into live download/verify/install progress in the same card without
// spawning extra confirmation dialogs.
Item {
    id: overlay

    property real cornerRadius: 0
    property bool shown: false

    // UpdateService.State constants.
    readonly property int stateIdle: 0
    readonly property int stateChecking: 1
    readonly property int stateUpToDate: 2
    readonly property int stateUpdateAvailable: 3
    readonly property int stateDownloading: 4
    readonly property int stateVerifying: 5
    readonly property int stateInstalling: 6
    readonly property int stateError: 7

    readonly property bool hasService: typeof updateService !== "undefined" && updateService !== null
    readonly property int serviceState: hasService ? updateService.state : stateIdle
    readonly property bool isDownloading: serviceState === stateDownloading
    readonly property bool isVerifying: serviceState === stateVerifying
    readonly property bool isInstalling: serviceState === stateInstalling
    readonly property bool isWorking: isDownloading || isVerifying || isInstalling
    readonly property bool isError: serviceState === stateError

    visible: shown
    anchors.fill: parent

    function open() {
        shown = true
    }

    function openAndStartUpdate() {
        shown = true
        if (hasService) {
            updateService.startUpdate()
        }
    }

    function dismiss() {
        if (isVerifying || isInstalling) {
            return
        }
        if (isDownloading && hasService) {
            updateService.cancelUpdate()
        }
        shown = false
    }

    // Dimmed backdrop covering the entire frameless window with matching radius.
    Rectangle {
        anchors.fill: parent
        radius: overlay.cornerRadius
        color: Qt.rgba(0, 0, 0, 0.58)

        // Block clicks from reaching the page underneath.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: {
                if (!overlay.isWorking) {
                    overlay.dismiss()
                }
            }
        }
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 36, 360)
        height: Math.min(parent.height - 40, contentCol.implicitHeight + 32)
        radius: 12
        color: ThemeColors.surfaceElevated
        border.width: 1
        border.color: ThemeColors.borderStrong

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: parent.radius
            anchors.rightMargin: parent.radius
            height: 1
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 0.18; color: ThemeColors.glassGlint }
                GradientStop { position: 0.72; color: ThemeColors.hairline }
                GradientStop { position: 1; color: "transparent" }
            }
        }

        // Prevent clicks inside the card from dismissing the backdrop.
        MouseArea {
            anchors.fill: parent
        }

        Column {
            id: contentCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            spacing: 12

            // Header: icon + title + version badge.
            Row {
                width: parent.width
                spacing: 10

                Rectangle {
                    width: 34
                    height: 34
                    radius: 9
                    color: overlay.isError ? ThemeColors.errorBg : ThemeColors.accentSoft
                    border.width: 1
                    border.color: overlay.isError ? ThemeColors.errorBorder : ThemeColors.accentBorder
                    anchors.verticalCenter: parent.verticalCenter

                    VectorIcon {
                        anchors.centerIn: parent
                        width: 17
                        height: 17
                        name: overlay.isError ? "alert" : "download"
                        color: overlay.isError ? ThemeColors.error : ThemeColors.accent
                    }
                }

                Column {
                    width: parent.width - 44
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    Text {
                        width: parent.width
                        text: {
                            if (overlay.isInstalling) return I18n.t("Installing and restarting...")
                            if (overlay.isVerifying) return I18n.t("Verifying package...")
                            if (overlay.isDownloading) return I18n.t("Downloading update...")
                            if (overlay.isError) return I18n.t("Update failed")
                            return I18n.t("New version available")
                        }
                        color: ThemeColors.foreground
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Text {
                        width: parent.width
                        text: {
                            if (!overlay.hasService) return ""
                            if (updateService.latestVersion.length > 0) {
                                return "v" + updateService.currentVersion + " → v" + updateService.latestVersion
                                    + (updateService.packageSize > 0 ? (" · " + updateService.packageSizeText) : "")
                            }
                            return "v" + updateService.currentVersion
                        }
                        color: ThemeColors.mutedForeground
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
            }

            // Release notes box (shown when asking user whether to update).
            Rectangle {
                width: parent.width
                height: Math.min(130, Math.max(54, notesText.implicitHeight + 18))
                radius: 8
                color: ThemeColors.fieldColor
                border.width: 1
                border.color: ThemeColors.border
                visible: !overlay.isWorking && !overlay.isError

                Flickable {
                    id: notesFlick
                    anchors.fill: parent
                    anchors.margins: 9
                    contentWidth: width
                    contentHeight: notesText.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: ScrollBar {
                        policy: notesFlick.contentHeight > notesFlick.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                        width: 6
                    }

                    Text {
                        id: notesText
                        width: notesFlick.width
                        text: {
                            if (!overlay.hasService) return ""
                            const notes = updateService.releaseNotes.trim()
                            return notes.length > 0 ? notes : I18n.t("Includes bug fixes and improvements.")
                        }
                        color: ThemeColors.secondaryForeground
                        font.pixelSize: 12
                        lineHeight: 1.4
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // Progress section (shown directly after clicking "Update Now").
            Column {
                width: parent.width
                spacing: 8
                visible: overlay.isWorking

                Rectangle {
                    width: parent.width
                    height: 6
                    radius: 3
                    color: ThemeColors.fieldColor
                    clip: true

                    Rectangle {
                        height: parent.height
                        radius: 3
                        width: overlay.isDownloading && overlay.hasService
                            ? Math.max(10, parent.width * Math.min(1, Math.max(0, updateService.downloadProgress)))
                            : parent.width
                        color: ThemeColors.accent
                        Behavior on width { NumberAnimation { duration: 120 } }
                    }
                }

                Item {
                    width: parent.width
                    height: Math.max(progressLeft.implicitHeight, progressRight.implicitHeight)

                    Text {
                        id: progressLeft
                        anchors.left: parent.left
                        anchors.right: progressRight.left
                        anchors.rightMargin: 8
                        color: ThemeColors.secondaryForeground
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        text: {
                            if (!overlay.hasService) return ""
                            if (overlay.isInstalling) return I18n.t("Applying update, TransAI will restart automatically.")
                            if (overlay.isVerifying) return I18n.t("Checking SHA-256 integrity...")
                            const parts = []
                            if (updateService.downloadedText.length > 0) parts.push(updateService.downloadedText)
                            if (updateService.downloadSpeedText.length > 0) parts.push(updateService.downloadSpeedText)
                            return parts.length > 0 ? parts.join(" · ") : I18n.t("Connecting to download mirror...")
                        }
                    }

                    Text {
                        id: progressRight
                        anchors.right: parent.right
                        color: ThemeColors.mutedForeground
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        text: overlay.isDownloading && overlay.hasService
                            ? (Math.round(updateService.downloadProgress * 100) + "%")
                            : ""
                    }
                }

                Text {
                    width: parent.width
                    visible: overlay.isDownloading && overlay.hasService && updateService.activeMirrorLabel.length > 0
                    text: I18n.t("Mirror: %1", overlay.hasService ? updateService.activeMirrorLabel : "")
                    color: ThemeColors.subtleForeground
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }

            // Error box (only if download/verification/install failed).
            Rectangle {
                width: parent.width
                height: errorText.implicitHeight + 16
                radius: 8
                color: ThemeColors.errorBg
                border.width: 1
                border.color: ThemeColors.errorBorder
                visible: overlay.isError

                Text {
                    id: errorText
                    anchors.fill: parent
                    anchors.margins: 8
                    text: overlay.hasService && updateService.errorMessage.length > 0
                        ? I18n.t(updateService.errorMessage)
                        : I18n.t("Could not complete the update.")
                    color: ThemeColors.error
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    lineHeight: 1.35
                }
            }

            // Action buttons row.
            Item {
                width: parent.width
                height: 32

                // Left subtle button: "Skip this version" (prompt state) or "Open Releases Page" (error state).
                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    visible: (!overlay.isWorking && !overlay.isError) || overlay.isError
                    text: overlay.isError ? I18n.t("Open Releases Page") : I18n.t("Skip this version")
                    color: leftLinkArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground
                    font.pixelSize: 12

                    MouseArea {
                        id: leftLinkArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (!overlay.hasService) return
                            if (overlay.isError) {
                                updateService.openReleasePage()
                            } else {
                                updateService.skipCurrentUpdate()
                                overlay.shown = false
                            }
                        }
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    // Secondary button ("Later" / "Cancel" / "Close").
                    Rectangle {
                        id: secondaryBtn
                        visible: !overlay.isVerifying && !overlay.isInstalling
                        width: Math.max(66, secondaryText.implicitWidth + 20)
                        height: 30
                        radius: 7
                        color: secondaryArea.pressed ? ThemeColors.surfacePressed
                             : (secondaryArea.containsMouse ? ThemeColors.surfaceHover : ThemeColors.chipBg)
                        border.width: 1
                        border.color: secondaryArea.containsMouse ? ThemeColors.borderStrong : ThemeColors.chipBorder

                        Accessible.role: Accessible.Button
                        Accessible.name: secondaryText.text
                        Accessible.onPressAction: secondaryArea.clicked(null)

                        Text {
                            id: secondaryText
                            anchors.centerIn: parent
                            text: overlay.isDownloading ? I18n.t("Cancel")
                                : (overlay.isError ? I18n.t("Close") : I18n.t("Later"))
                            color: ThemeColors.foreground
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }

                        MouseArea {
                            id: secondaryArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: overlay.dismiss()
                        }
                    }

                    // Primary button ("Update Now" / "Retry").
                    Rectangle {
                        id: primaryBtn
                        visible: !overlay.isWorking
                        width: Math.max(84, primaryText.implicitWidth + 22)
                        height: 30
                        radius: 7
                        color: primaryArea.pressed ? ThemeColors.accent
                             : (primaryArea.containsMouse ? ThemeColors.accentHover : ThemeColors.accent)

                        Accessible.role: Accessible.Button
                        Accessible.name: primaryText.text
                        Accessible.onPressAction: primaryArea.clicked(null)

                        Text {
                            id: primaryText
                            anchors.centerIn: parent
                            text: overlay.isError ? I18n.t("Retry") : I18n.t("Update Now")
                            color: ThemeColors.accentForeground
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: primaryArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (overlay.hasService) {
                                    updateService.startUpdate()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
