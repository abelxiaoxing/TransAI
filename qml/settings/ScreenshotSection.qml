import QtQuick
import QtQuick.Controls
import ".."

// "Screenshot Translation" card: routing mode, vision model override,
// capability warning and collapsible advanced image encoding controls.
SectionCard {
    id: section
    title: I18n.t("Screenshot Translation")

    readonly property int fontSizeHint: 12
    readonly property int fontSizeNormal: 13
    readonly property real controlRadius: 8
    readonly property int controlHeight: 34

    property string selectedVisionModel: ""
    property string translateMode: "auto"
    property string currentModel: ""
    property var detector: null
    property bool advancedExpanded: false
    property alias autoCopyEnabled: ocrAutoCopySwitch.checked

    signal edited()
    signal saveRequested()

    function visionModelChoices() {
        const choices = [I18n.t("Follow current model")]
        const stored = selectedVisionModel.trim()
        const detected = detector ? detector.availableModels : []
        if (stored.length > 0 && detected.indexOf(stored) === -1) {
            choices.push(stored)
        }
        return choices.concat(detected)
    }

    function restoreVisionModel(stored) {
        selectedVisionModel = stored
        const choices = visionModelChoices()
        visionModelCombo.currentIndex = Math.max(0, choices.indexOf(
            stored.trim().length > 0 ? stored.trim() : choices[0]))
    }

    function restoreAdvanced(maxImageWidth, jpegQuality) {
        maxWidthInput.text = String(maxImageWidth)
        jpegQualityInput.text = String(jpegQuality)
    }

    function restoreMode(mode) {
        translateMode = (mode === "vision" || mode === "ocr") ? mode : "auto"
        modeCombo.currentIndex = translateMode === "vision" ? 1 : (translateMode === "ocr" ? 2 : 0)
    }

    function maxImageWidth() {
        return maxWidthInput.acceptableInput ? parseInt(maxWidthInput.text) : -1
    }
    function jpegQuality() {
        return jpegQualityInput.acceptableInput ? parseInt(jpegQualityInput.text) : -1
    }

    SettingsRow {
        label: I18n.t("MODE")

        ThemedComboBox {
            id: modeCombo
            width: parent.width
            model: [I18n.t("Auto"), I18n.t("Vision model"), "OCR"]
            onActivated: function(index) {
                section.translateMode = index === 1 ? "vision" : (index === 2 ? "ocr" : "auto")
                section.saveRequested()
            }
        }
    }

    Text {
        width: parent.width
        leftPadding: section.fieldColumnX
        visible: section.translateMode === "ocr" && !ocrEngine.available
        text: ocrEngine.unavailableReason.length > 0
              ? I18n.t(ocrEngine.unavailableReason)
              : I18n.t("OCR is not available on this platform")
        color: ThemeColors.warningText
        font.pixelSize: section.fontSizeHint
        wrapMode: Text.WordWrap
        lineHeight: 1.35
    }

    SettingsRow {
        label: I18n.t("VISION MODEL")

        ThemedComboBox {
            id: visionModelCombo
            width: parent.width
            model: section.visionModelChoices()
            onActivated: function(index) {
                section.selectedVisionModel = index === 0 ? "" : model[index]
                section.saveRequested()
            }
        }
    }

    Text {
        width: parent.width
        leftPadding: section.fieldColumnX
        readonly property string effectiveVisionModel: section.selectedVisionModel.trim().length > 0
            ? section.selectedVisionModel.trim() : section.currentModel.trim()
        readonly property string visionStatus: {
            void setting.visionCapabilitiesVersion
            void setting.provider
            void setting.openaiApiServer
            void setting.ollamaApiServer
            return effectiveVisionModel.length > 0 ? setting.visionModelStatus(effectiveVisionModel) : "unknown"
        }
        readonly property bool showAutoHint: section.translateMode === "auto"
            && ocrEngine.available && effectiveVisionModel.length > 0
        readonly property bool showVisionRejectedWarning: effectiveVisionModel.length > 0
            && visionStatus === "confirmed-text-only"
            && (section.translateMode === "vision"
                || (section.translateMode === "auto" && !ocrEngine.available))
        visible: showAutoHint || showVisionRejectedWarning
        text: {
            if (showVisionRejectedWarning) {
                return I18n.t("This model previously rejected image input. Pick a vision-capable model or switch to Auto/OCR.")
            }
            if (visionStatus === "confirmed-vision") {
                return I18n.t("Auto: verified vision support for this model.")
            }
            if (visionStatus === "confirmed-text-only") {
                return I18n.t("Auto: image input rejected by this model — using local OCR.")
            }
            return I18n.t("Auto: tries vision first and automatically falls back to local OCR if unsupported.")
        }
        color: showVisionRejectedWarning ? ThemeColors.warningText
             : (visionStatus === "confirmed-vision" ? ThemeColors.success : ThemeColors.mutedForeground)
        font.pixelSize: section.fontSizeHint
        wrapMode: Text.WordWrap
        lineHeight: 1.35
    }

    SettingsRow {
        label: I18n.t("OCR COPY")

        Row {
            id: ocrAutoCopyRow
            width: parent.width
            height: Math.max(ocrAutoCopySwitch.height, ocrAutoCopyLabel.implicitHeight)
            spacing: 10

            ThemedSwitch {
                id: ocrAutoCopySwitch
                anchors.verticalCenter: parent.verticalCenter
                accessibleLabel: I18n.t("Auto-copy OCR text and sync edits to clipboard")
                onToggled: section.saveRequested()
            }

            Text {
                id: ocrAutoCopyLabel
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, parent.width - ocrAutoCopySwitch.width - 10)
                text: I18n.t("Auto-copy OCR text and sync edits to clipboard")
                color: ThemeColors.secondaryForeground
                font.pixelSize: section.fontSizeHint
                wrapMode: Text.WordWrap
            }
        }
    }

    Item {
        width: advancedRow.implicitWidth
        height: 22
        Accessible.role: Accessible.Button
        Accessible.name: I18n.t("Advanced")
        Accessible.onPressAction: advancedToggleArea.clicked(null)

        Row {
            id: advancedRow
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5

            VectorIcon {
                width: 12
                height: 12
                anchors.verticalCenter: parent.verticalCenter
                name: section.advancedExpanded ? "chevron-down" : "chevron-right"
                color: advancedToggleArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: I18n.t("Advanced")
                color: advancedToggleArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground
                font.pixelSize: 12
                font.weight: Font.Medium
            }
        }

        MouseArea {
            id: advancedToggleArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: section.advancedExpanded = !section.advancedExpanded
        }
    }

    Column {
        width: parent.width
        spacing: 9
        visible: section.advancedExpanded

        SettingsRow {
            label: I18n.t("MAX IMAGE WIDTH")

            Column {
                width: parent.width
                spacing: 4

                Row {
                    width: parent.width
                    spacing: 8

                    TextField {
                        id: maxWidthInput
                        width: 110
                        height: section.controlHeight
                        color: ThemeColors.foreground
                        selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
                        selectedTextColor: ThemeColors.foreground
                        font.pixelSize: section.fontSizeNormal
                        leftPadding: 11
                        rightPadding: 11
                        verticalAlignment: TextInput.AlignVCenter
                        validator: IntValidator { bottom: 512; top: 8192 }
                        onTextChanged: section.edited()

                        background: Rectangle {
                            color: maxWidthInput.activeFocus ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor
                            radius: section.controlRadius
                            border.width: 1
                            border.color: !maxWidthInput.acceptableInput ? ThemeColors.error
                                        : (maxWidthInput.activeFocus ? ThemeColors.borderActive
                                           : (maxWidthInput.hovered ? ThemeColors.borderStrong : ThemeColors.border))
                            Behavior on color { ColorAnimation { duration: 120 } }
                        }
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "px · 512–8192"
                        color: ThemeColors.subtleForeground
                        font.pixelSize: section.fontSizeHint
                    }
                }

                Text {
                    width: parent.width
                    visible: !maxWidthInput.acceptableInput
                    text: I18n.t("Enter a value between %1 and %2", 512, 8192)
                    color: ThemeColors.error
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
        }

        SettingsRow {
            label: I18n.t("JPEG QUALITY")

            Column {
                width: parent.width
                spacing: 4

                Row {
                    width: parent.width
                    spacing: 8

                    TextField {
                        id: jpegQualityInput
                        width: 110
                        height: section.controlHeight
                        color: ThemeColors.foreground
                        selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
                        selectedTextColor: ThemeColors.foreground
                        font.pixelSize: section.fontSizeNormal
                        leftPadding: 11
                        rightPadding: 11
                        verticalAlignment: TextInput.AlignVCenter
                        validator: IntValidator { bottom: 10; top: 100 }
                        onTextChanged: section.edited()

                        background: Rectangle {
                            color: jpegQualityInput.activeFocus ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor
                            radius: section.controlRadius
                            border.width: 1
                            border.color: !jpegQualityInput.acceptableInput ? ThemeColors.error
                                        : (jpegQualityInput.activeFocus ? ThemeColors.borderActive
                                           : (jpegQualityInput.hovered ? ThemeColors.borderStrong : ThemeColors.border))
                            Behavior on color { ColorAnimation { duration: 120 } }
                        }
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "% · 10–100"
                        color: ThemeColors.subtleForeground
                        font.pixelSize: section.fontSizeHint
                    }
                }

                Text {
                    width: parent.width
                    visible: !jpegQualityInput.acceptableInput
                    text: I18n.t("Enter a value between %1 and %2", 10, 100)
                    color: ThemeColors.error
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
