import QtQuick
import QtQuick.Controls
import ".."

// "Software Update" card: current version, one-click check/update, toggle for
// silent startup checks, and China-friendly download mirror configuration.
SectionCard {
    id: section
    title: I18n.t("Software Update")

    readonly property int fontSizeHint: 12
    readonly property int fontSizeNormal: 13
    readonly property real controlRadius: 8
    readonly property int controlHeight: 34

    // UpdateService.State mirror (keeps QML independent of enum import).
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
    readonly property bool isBusy: hasService && updateService.busy
    readonly property bool isWorking: isDownloading || isVerifying || isInstalling

    property alias autoCheckEnabled: autoCheckSwitch.checked
    property string mirrorMode: "auto"
    property alias customMirrorText: customMirrorInput.text

    signal edited()
    signal saveRequested()
    signal updateNowRequested()

    function restoreMirrorMode(mode) {
        mirrorMode = (mode === "direct" || mode === "custom") ? mode : "auto"
        mirrorCombo.currentIndex = mirrorMode === "direct" ? 1 : (mirrorMode === "custom" ? 2 : 0)
    }

    function mirrorModeFromIndex(index) {
        return index === 1 ? "direct" : (index === 2 ? "custom" : "auto")
    }

    function statusSummary() {
        if (!hasService) return ""
        switch (serviceState) {
        case stateChecking:
            return I18n.t("Checking for updates...")
        case stateUpToDate:
            return I18n.t("You're up to date")
        case stateUpdateAvailable:
            return I18n.t("New version available: v%1", updateService.latestVersion)
        case stateDownloading: {
            const pct = Math.round(updateService.downloadProgress * 100)
            return I18n.t("Downloading... %1%", pct)
        }
        case stateVerifying:
            return I18n.t("Verifying package...")
        case stateInstalling:
            return I18n.t("Installing and restarting...")
        case stateError:
            return I18n.t("Update failed")
        }
        return ""
    }

    function statusColor() {
        switch (serviceState) {
        case stateUpToDate: return ThemeColors.success
        case stateUpdateAvailable: return ThemeColors.accent
        case stateError: return ThemeColors.error
        }
        return ThemeColors.mutedForeground
    }

    SettingsRow {
        label: I18n.t("VERSION")

        Item {
            width: parent.width
            height: Math.max(versionColumn.implicitHeight, actionButton.height)

            Column {
                id: versionColumn
                anchors.left: parent.left
                anchors.right: actionButton.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Text {
                    text: "v" + (section.hasService ? updateService.currentVersion : "1.0.0")
                    color: ThemeColors.foreground
                    font.pixelSize: section.fontSizeNormal
                    font.weight: Font.DemiBold
                }

                Text {
                    width: parent.width
                    visible: text.length > 0
                    text: section.statusSummary()
                    color: section.statusColor()
                    font.pixelSize: section.fontSizeHint
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                id: actionButton
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(82, actionLabel.implicitWidth + 22)
                height: 30
                radius: 7
                readonly property bool isPrimary: section.serviceState === section.stateUpdateAvailable
                readonly property bool isCancel: section.isDownloading
                readonly property bool clickable: section.hasService
                    && section.serviceState !== section.stateChecking
                    && !section.isVerifying && !section.isInstalling

                color: {
                    if (!clickable) return ThemeColors.chipBg
                    if (isPrimary) {
                        return actionArea.pressed ? ThemeColors.accent
                             : (actionArea.containsMouse ? ThemeColors.accentHover : ThemeColors.accent)
                    }
                    return actionArea.pressed ? ThemeColors.surfacePressed
                         : (actionArea.containsMouse ? ThemeColors.surfaceHover : ThemeColors.chipBg)
                }
                border.width: isPrimary ? 0 : 1
                border.color: actionArea.containsMouse && clickable ? ThemeColors.borderStrong : ThemeColors.chipBorder
                opacity: clickable ? 1.0 : 0.6

                Accessible.role: Accessible.Button
                Accessible.name: actionLabel.text
                Accessible.onPressAction: if (clickable) actionArea.clicked(null)

                Text {
                    id: actionLabel
                    anchors.centerIn: parent
                    text: {
                        if (section.isDownloading) return I18n.t("Cancel")
                        if (section.serviceState === section.stateChecking) return I18n.t("Checking")
                        if (section.serviceState === section.stateUpdateAvailable) return I18n.t("Update Now")
                        return I18n.t("Check for Updates")
                    }
                    color: actionButton.isPrimary ? ThemeColors.accentForeground : ThemeColors.foreground
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: actionArea
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: actionButton.clickable
                    cursorShape: actionButton.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: {
                        if (!section.hasService) return
                        if (section.isDownloading) {
                            updateService.cancelUpdate()
                        } else if (section.serviceState === section.stateUpdateAvailable) {
                            section.updateNowRequested()
                        } else {
                            updateService.checkForUpdates(false)
                        }
                    }
                }
            }
        }
    }

    // Inline download/verification progress bar when updating from Settings.
    Column {
        width: parent.width
        leftPadding: section.fieldColumnX
        spacing: 5
        visible: section.isWorking

        Rectangle {
            width: parent.width - section.fieldColumnX
            height: 5
            radius: 2.5
            color: ThemeColors.fieldColor
            clip: true

            Rectangle {
                height: parent.height
                radius: 2.5
                width: section.isDownloading && section.hasService
                    ? Math.max(8, parent.width * Math.min(1, Math.max(0, updateService.downloadProgress)))
                    : parent.width
                color: ThemeColors.accent
                Behavior on width { NumberAnimation { duration: 120 } }
            }
        }

        Text {
            width: parent.width - section.fieldColumnX
            color: ThemeColors.mutedForeground
            font.pixelSize: 11
            elide: Text.ElideRight
            text: {
                if (!section.hasService) return ""
                const parts = []
                if (updateService.downloadedText.length > 0) parts.push(updateService.downloadedText)
                if (updateService.downloadSpeedText.length > 0) parts.push(updateService.downloadSpeedText)
                if (updateService.activeMirrorLabel.length > 0) parts.push(updateService.activeMirrorLabel)
                return parts.join(" · ")
            }
        }
    }

    // Error details + manual release-page fallback link.
    Column {
        width: parent.width
        leftPadding: section.fieldColumnX
        spacing: 4
        visible: section.serviceState === section.stateError && section.hasService && updateService.errorMessage.length > 0

        Text {
            width: parent.width - section.fieldColumnX
            text: section.hasService ? I18n.t(updateService.errorMessage) : ""
            color: ThemeColors.error
            font.pixelSize: section.fontSizeHint
            wrapMode: Text.WordWrap
            lineHeight: 1.35
        }

        Text {
            text: I18n.t("Open Releases Page")
            color: manualLinkArea.containsMouse ? ThemeColors.accentHover : ThemeColors.accent
            font.pixelSize: section.fontSizeHint
            font.underline: manualLinkArea.containsMouse

            MouseArea {
                id: manualLinkArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (section.hasService) updateService.openReleasePage()
            }
        }
    }

    SettingsRow {
        label: I18n.t("AUTO CHECK")

        Row {
            width: parent.width
            spacing: 10

            ThemedSwitch {
                id: autoCheckSwitch
                anchors.verticalCenter: parent.verticalCenter
                accessibleLabel: I18n.t("Check for updates automatically on startup")
                onToggled: section.saveRequested()
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, parent.width - autoCheckSwitch.width - 10)
                text: I18n.t("Check for updates automatically on startup")
                color: ThemeColors.secondaryForeground
                font.pixelSize: section.fontSizeHint
                wrapMode: Text.WordWrap
            }
        }
    }

    SettingsRow {
        label: I18n.t("DOWNLOAD SOURCE")

        ThemedComboBox {
            id: mirrorCombo
            width: parent.width
            model: [
                I18n.t("Auto (China accelerated)"),
                I18n.t("GitHub direct"),
                I18n.t("Custom mirror")
            ]
            onActivated: function(index) {
                section.mirrorMode = section.mirrorModeFromIndex(index)
                section.saveRequested()
            }
        }
    }

    SettingsRow {
        visible: section.mirrorMode === "custom"
        label: I18n.t("MIRROR URL")

        TextField {
            id: customMirrorInput
            width: parent.width
            height: section.controlHeight
            placeholderText: "https://edgeone.gh-proxy.org/"
            placeholderTextColor: ThemeColors.subtleForeground
            color: ThemeColors.foreground
            selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
            selectedTextColor: ThemeColors.foreground
            font.pixelSize: section.fontSizeNormal
            leftPadding: 11
            rightPadding: 11
            verticalAlignment: TextInput.AlignVCenter
            onTextEdited: section.edited()

            background: Rectangle {
                color: customMirrorInput.activeFocus ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor
                radius: section.controlRadius
                border.width: 1
                border.color: customMirrorInput.activeFocus ? ThemeColors.borderActive
                            : (customMirrorInput.hovered ? ThemeColors.borderStrong : ThemeColors.border)
                Behavior on color { ColorAnimation { duration: 120 } }
            }
        }
    }
}
