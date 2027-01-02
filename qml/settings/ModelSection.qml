import QtQuick
import QtQuick.Controls
import TransAI
import ".."

// "Model" card: editable model field with auto-complete dropdown, server
// model detection (owns ModelDiscoveryService) and detection status banner.
SectionCard {
    id: section
    title: I18n.t("Model")

    readonly property int fontSizeSmall: 12
    readonly property int fontSizeNormal: 13
    readonly property real controlRadius: 8
    readonly property int controlHeight: 34

    property alias modelText: modelInput.text
    readonly property var detector: modelDetector
    readonly property bool popupOpen: modelPopup.opened
    property bool detectAllowed: false

    property string modelFilter: ""
    property int highlightedIndex: -1
    property real modelPopupClosedAt: 0
    property bool openPopupAfterDetect: false

    readonly property var filteredModels: {
        const all = modelDetector.availableModels
        const needle = modelFilter.trim().toLowerCase()
        if (needle.length === 0) {
            return all
        }
        const out = []
        for (var i = 0; i < all.length; ++i) {
            if (all[i].toLowerCase().indexOf(needle) !== -1) {
                out.push(all[i])
            }
        }
        return out
    }

    signal edited()
    signal saveRequested()
    signal detectRequested()

    function detect(server, key, provider, force) {
        if (!force && modelDetector.isFresh(server, key, provider)) {
            return
        }
        modelDetector.detectModels(server, key, provider)
    }

    function openModelPopup() {
        modelFilter = ""
        highlightedIndex = filteredModels.indexOf(modelInput.text.trim())
        if (highlightedIndex < 0 && filteredModels.length > 0) highlightedIndex = 0
        modelPopup.open()
    }

    function moveHighlight(delta) {
        const count = filteredModels.length
        if (count === 0) {
            highlightedIndex = -1
            return
        }
        if (highlightedIndex < 0) highlightedIndex = delta > 0 ? 0 : count - 1
        else highlightedIndex = (highlightedIndex + delta + count) % count
        modelList.positionViewAtIndex(highlightedIndex, ListView.Contain)
    }

    function focusInput() {
        modelInput.forceActiveFocus()
        modelInput.selectAll()
    }

    function closePopup() {
        modelPopup.close()
    }

    function handleModelFieldTap() {
        if (modelDetector.availableModels.length > 0) {
            openModelPopup()
        } else if (!modelDetector.isDetecting && section.detectAllowed) {
            section.openPopupAfterDetect = true
            section.detectRequested()
        }
    }

    ModelDiscoveryService {
        id: modelDetector
        onAvailableModelsChanged: {
            if (section.openPopupAfterDetect && availableModels.length > 0) {
                section.openModelPopup()
                section.openPopupAfterDetect = false
            }
        }
        onIsDetectingChanged: {
            if (!isDetecting && (error !== "" || availableModels.length === 0)) {
                section.openPopupAfterDetect = false
            }
        }
    }

    SettingsRow {
        label: I18n.t("MODEL")

        Row {
            width: parent.width
            spacing: 7

            Item {
                id: modelRow
                width: parent.width - detectButton.width - 7
                height: section.controlHeight

                TextField {
                    id: modelInput
                    anchors.fill: parent
                    color: ThemeColors.foreground
                    selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
                    selectedTextColor: ThemeColors.foreground
                    font.pixelSize: section.fontSizeNormal
                    leftPadding: 11
                    rightPadding: 30
                    verticalAlignment: TextInput.AlignVCenter
                    onTextChanged: {
                        section.edited()
                        if (modelPopup.opened && activeFocus) {
                            section.modelFilter = text
                            section.highlightedIndex = section.filteredModels.length > 0 ? 0 : -1
                        }
                    }

                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Down) {
                            if (!modelPopup.opened && modelDetector.availableModels.length > 0) {
                                section.openModelPopup()
                            } else if (modelPopup.opened) {
                                section.moveHighlight(1)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_Up && modelPopup.opened) {
                            section.moveHighlight(-1)
                            event.accepted = true
                        } else if (event.key === Qt.Key_Escape && modelPopup.opened) {
                            modelPopup.close()
                            event.accepted = true
                        } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                            && modelPopup.opened && section.filteredModels.length > 0) {
                            const pickIdx = (section.highlightedIndex >= 0 && section.highlightedIndex < section.filteredModels.length)
                                ? section.highlightedIndex : 0
                            modelInput.text = section.filteredModels[pickIdx]
                            modelPopup.close()
                            section.saveRequested()
                            event.accepted = true
                        }
                    }

                    TapHandler {
                        onTapped: {
                            if (Date.now() - section.modelPopupClosedAt > 250) {
                                section.handleModelFieldTap()
                            }
                        }
                    }

                    background: Rectangle {
                        color: modelInput.activeFocus || modelPopup.opened ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor
                        radius: section.controlRadius
                        border.width: 1
                        border.color: modelPopup.opened || modelInput.activeFocus ? ThemeColors.borderActive
                                    : (modelInput.hovered ? ThemeColors.borderStrong : ThemeColors.border)
                        Behavior on color { ColorAnimation { duration: 120 } }
                        Behavior on border.color { ColorAnimation { duration: 120 } }
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 11
                        anchors.rightMargin: 30
                        anchors.verticalCenter: parent.verticalCenter
                        visible: modelInput.text.length === 0 && !modelInput.activeFocus
                        text: modelDetector.availableModels.length > 0
                              ? I18n.t("Select from the list, or type a name")
                              : I18n.t("Type a model name, or detect from the server")
                        color: ThemeColors.subtleForeground
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }

                Item {
                    id: modelDropdownArrow
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    width: 24
                    height: 24
                    visible: modelDetector.availableModels.length > 0
                    Accessible.role: Accessible.Button
                    Accessible.name: I18n.t("Toggle model list")
                    Accessible.onPressAction: modelArrowArea.clicked(null)

                    VectorIcon {
                        anchors.centerIn: parent
                        width: 13
                        height: 13
                        name: modelPopup.opened ? "chevron-up" : "chevron-down"
                        color: modelPopup.opened || modelArrowArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground
                    }

                    MouseArea {
                        id: modelArrowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (modelPopup.opened) {
                                modelPopup.close()
                            } else if (Date.now() - section.modelPopupClosedAt > 250) {
                                section.openModelPopup()
                            }
                        }
                    }
                }

                Popup {
                    id: modelPopup
                    property bool openUpward: false
                    property real listMaxHeight: 240

                    x: 0
                    y: openUpward ? -implicitHeight - 5 : modelRow.height + 5
                    width: modelRow.width
                    implicitHeight: section.filteredModels.length === 0 ? 42 : Math.min(modelList.contentHeight + 10, listMaxHeight)
                    padding: 5
                    focus: false
                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                    onAboutToShow: {
                        const rowY = modelRow.mapToItem(null, 0, 0).y
                        const win = modelRow.Window.window
                        const winHeight = win ? win.height : 460
                        const below = winHeight - rowY - modelRow.height - 12
                        const above = rowY - 12
                        const desired = Math.min(modelList.contentHeight + 10, 240)
                        openUpward = below < desired && above > below
                        listMaxHeight = Math.max(96, Math.min(240, openUpward ? above : below))
                        const current = section.filteredModels.indexOf(modelInput.text.trim())
                        if (current >= 0) {
                            modelList.positionViewAtIndex(current, ListView.Center)
                        }
                    }

                    onClosed: {
                        section.modelFilter = ""
                        section.modelPopupClosedAt = Date.now()
                    }

                    contentItem: Item {
                        ListView {
                            id: modelList
                            anchors.fill: parent
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            model: section.filteredModels
                            ScrollIndicator.vertical: ScrollIndicator {}

                            delegate: ItemDelegate {
                                required property int index
                                required property string modelData
                                width: modelList.width
                                height: 30
                                hoverEnabled: true
                                focusPolicy: Qt.NoFocus
                                onHoveredChanged: if (hovered) section.highlightedIndex = index

                                contentItem: Row {
                                    spacing: 8
                                    leftPadding: 8
                                    rightPadding: 8

                                    Rectangle {
                                        width: 5
                                        height: 5
                                        radius: 2.5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: modelInput.text.trim() === modelData ? ThemeColors.accent : "transparent"
                                    }

                                    Text {
                                        width: Math.max(0, parent.width - 29)
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData
                                        color: modelInput.text.trim() === modelData ? ThemeColors.foreground : ThemeColors.secondaryForeground
                                        font.pixelSize: 13
                                        font.weight: modelInput.text.trim() === modelData ? Font.DemiBold : Font.Normal
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                    }
                                }

                                background: Rectangle {
                                    color: hovered || section.highlightedIndex === index ? ThemeColors.rowHighlightColor : "transparent"
                                    radius: 6
                                }

                                onClicked: {
                                    const picked = modelData
                                    modelPopup.close()
                                    modelInput.text = picked
                                    section.saveRequested()
                                }
                            }
                        }

                        Text {
                            anchors.centerIn: parent
                            visible: section.filteredModels.length === 0
                            text: I18n.t("No matching models")
                            color: ThemeColors.subtleForeground
                            font.pixelSize: 12
                        }
                    }

                    background: Rectangle {
                        color: ThemeColors.surfaceElevated
                        radius: 10
                        border.width: 1
                        border.color: ThemeColors.popupBorder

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
                    }
                }
            }

            Rectangle {
                id: detectButton
                width: Math.max(66, detectButtonLabel.implicitWidth + 22)
                height: section.controlHeight
                radius: section.controlRadius
                color: detectArea.pressed
                    ? Qt.alpha(ThemeColors.accent, 0.24)
                    : (detectArea.containsMouse && !modelDetector.isDetecting
                       ? Qt.alpha(ThemeColors.accent, 0.20)
                       : ThemeColors.accentSoft)
                opacity: modelDetector.isDetecting ? 0.55 : 1.0
                border.width: 1
                border.color: detectArea.containsMouse && !modelDetector.isDetecting
                    ? ThemeColors.borderActive
                    : ThemeColors.accentBorder
                Behavior on color { ColorAnimation { duration: 110 } }
                Accessible.role: Accessible.Button
                Accessible.name: detectButtonLabel.text
                Accessible.onPressAction: detectArea.clicked(null)

                Text {
                    id: detectButtonLabel
                    anchors.centerIn: parent
                    text: modelDetector.isDetecting ? I18n.t("Scanning")
                          : modelDetector.availableModels.length > 0 ? I18n.t("Refresh")
                          : I18n.t("Detect")
                    color: ThemeColors.accentHover
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: detectArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: modelDetector.isDetecting ? Qt.ArrowCursor : Qt.PointingHandCursor
                    onClicked: {
                        if (!modelDetector.isDetecting) {
                            section.openPopupAfterDetect = true
                            section.detectRequested()
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        width: parent.width
        height: modelDetectTip.visible ? modelDetectTip.implicitHeight + 14 : 0
        visible: modelDetectTip.text.length > 0
        radius: 8
        color: modelDetector.error !== "" ? ThemeColors.errorBg : ThemeColors.chipBg
        border.width: 1
        border.color: modelDetector.error !== "" ? ThemeColors.errorBorder : ThemeColors.border
        Behavior on height { NumberAnimation { duration: 140 } }

        Text {
            id: modelDetectTip
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            text: {
                if (modelDetector.error !== "") {
                    if (modelDetector.availableModels.length > 0) {
                        return I18n.t("%1 (keeping %2 cached models)", modelDetector.error, modelDetector.availableModels.length)
                    }
                    return modelDetector.error
                }
                if (modelDetector.availableModels.length > 0) {
                    return modelDetector.lastDetectedTime.length > 0
                        ? I18n.t("%1 models detected · %2", modelDetector.availableModels.length, modelDetector.lastDetectedTime)
                        : I18n.t("%1 models detected — pick one from the dropdown.", modelDetector.availableModels.length)
                }
                return ""
            }
            color: modelDetector.error !== "" ? ThemeColors.error : ThemeColors.mutedForeground
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }
}
