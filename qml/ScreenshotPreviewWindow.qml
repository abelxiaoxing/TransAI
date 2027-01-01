import QtQuick
import QtQuick.Controls
import QtQuick.Window
import "."

// Independent floating high-resolution preview for vision screenshot sessions.
// Opens alongside the main window so users can read small text and compare the
// original capture side-by-side with the translation without covering results.
Window {
    id: previewWindow

    property var hostWindow: null
    property string imageSource: ""
    property size naturalPixelSize: Qt.size(0, 0)
    property var sourceImage: null
    property bool pinned: false
    property bool canExtractText: false
    property bool manuallyMoved: false
    property real zoom: 1.0
    property real panX: 0
    property real panY: 0
    readonly property bool hovered: rootHover.hovered
    readonly property int chromePadding: 8

    signal pinRequested()
    signal pinToggled()
    signal extractRequested()
    signal dismissRequested()

    visible: false
    transientParent: hostWindow
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    color: windowDismiss.useTransparentRoundedWindow ? "transparent" : ThemeColors.background

    function resetView() {
        zoom = 1.0
        panX = 0
        panY = 0
    }

    function clampPan() {
        const maxX = Math.max(0, (previewImage.width - viewport.width) / 2)
        const maxY = Math.max(0, (previewImage.height - viewport.height) / 2)
        panX = Math.max(-maxX, Math.min(maxX, panX))
        panY = Math.max(-maxY, Math.min(maxY, panY))
    }

    function applyZoom(nextZoom) {
        const clamped = nextZoom < 1.04 ? 1.0 : Math.min(4.0, nextZoom)
        zoom = clamped
        if (clamped <= 1.0) {
            panX = 0
            panY = 0
        } else {
            clampPan()
            if (!pinned) pinRequested()
        }
    }

    function reposition() {
        if (!hostWindow) return
        const area = windowDismiss.availableGeometry(hostWindow)
        if (area.width <= 0 || area.height <= 0) return
        const dpr = Math.max(1.0, hostWindow.screen ? hostWindow.screen.devicePixelRatio : Screen.devicePixelRatio)
        const pxW = naturalPixelSize.width > 0 ? naturalPixelSize.width : previewImage.sourceSize.width
        const pxH = naturalPixelSize.height > 0 ? naturalPixelSize.height : previewImage.sourceSize.height
        const dipW = Math.max(1, Math.round((pxW > 0 ? pxW : 320) / dpr))
        const dipH = Math.max(1, Math.round((pxH > 0 ? pxH : 200) / dpr))
        const hostRect = Qt.rect(hostWindow.x, hostWindow.y, hostWindow.width, hostWindow.height)
        const geom = windowDismiss.computePreviewWindowGeometry(hostRect, Qt.size(dipW, dipH), area, chromePadding)
        if (geom.width > 0 && geom.height > 0) {
            windowDismiss.setWindowGeometry(previewWindow, geom)
        }
    }

    function openPreview(keepPinned) {
        if (!imageSource || !hostWindow) return
        const wasVisible = visible
        if (!wasVisible) {
            resetView()
            manuallyMoved = false
            reposition()
            frame.opacity = 0
            show()
            fadeIn.restart()
        }
        if (keepPinned && !pinned) {
            pinRequested()
        }
    }

    function closePreview() {
        fadeIn.stop()
        copyFeedback.stop()
        if (visible) hide()
        resetView()
        manuallyMoved = false
    }

    Component.onCompleted: windowDismiss.trackAuxiliaryWindow(previewWindow)

    onImageSourceChanged: {
        resetView()
        manuallyMoved = false
        if (visible) reposition()
    }

    onNaturalPixelSizeChanged: {
        if (visible && !manuallyMoved) reposition()
    }

    Rectangle {
        id: frame
        anchors.fill: parent
        radius: windowDismiss.useTransparentRoundedWindow ? 12 : 0
        color: ThemeColors.surfaceElevated
        border.width: windowDismiss.usesNativeBorder ? 0 : 1
        border.color: ThemeColors.popupBorder
        clip: true

        Rectangle {
            z: 5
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

        NumberAnimation {
            id: fadeIn
            target: frame
            property: "opacity"
            from: 0; to: 1
            duration: 110
            easing.type: Easing.OutCubic
        }

        HoverHandler {
            id: rootHover
        }

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape) {
                previewWindow.dismissRequested()
                event.accepted = true
            }
        }

        Item {
            id: viewport
            anchors.fill: parent
            anchors.margins: previewWindow.chromePadding
            clip: true

            readonly property real dpr: Math.max(1.0,
                previewWindow.hostWindow && previewWindow.hostWindow.screen
                    ? previewWindow.hostWindow.screen.devicePixelRatio : Screen.devicePixelRatio)
            readonly property real dipW: previewWindow.naturalPixelSize.width > 0
                ? previewWindow.naturalPixelSize.width / dpr
                : (previewImage.sourceSize.width > 0 ? previewImage.sourceSize.width / dpr : width)
            readonly property real dipH: previewWindow.naturalPixelSize.height > 0
                ? previewWindow.naturalPixelSize.height / dpr
                : (previewImage.sourceSize.height > 0 ? previewImage.sourceSize.height / dpr : height)
            readonly property real baseScale: (dipW > 0 && dipH > 0 && width > 0 && height > 0)
                ? Math.min(1.0, width / dipW, height / dipH) : 1.0
            readonly property real baseW: Math.max(1, Math.round(dipW * baseScale))
            readonly property real baseH: Math.max(1, Math.round(dipH * baseScale))

            onWidthChanged: previewWindow.clampPan()
            onHeightChanged: previewWindow.clampPan()

            Image {
                id: previewImage
                width: Math.max(1, Math.round(viewport.baseW * previewWindow.zoom))
                height: Math.max(1, Math.round(viewport.baseH * previewWindow.zoom))
                x: Math.round((viewport.width - width) / 2 + previewWindow.panX)
                y: Math.round((viewport.height - height) / 2 + previewWindow.panY)
                source: previewWindow.visible ? previewWindow.imageSource : ""
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                asynchronous: true
                cache: false
            }

            MouseArea {
                id: interactionArea
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                hoverEnabled: true
                cursorShape: previewWindow.zoom > 1.01
                    ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor)
                    : (pressed ? Qt.ClosedHandCursor : Qt.ArrowCursor)

                property bool panning: false
                property point pressGlobal: Qt.point(0, 0)
                property point startPan: Qt.point(0, 0)
                property point startWinPos: Qt.point(0, 0)

                onPressed: function(mouse) {
                    const g = mapToGlobal(mouse.x, mouse.y)
                    pressGlobal = Qt.point(g.x, g.y)
                    if (previewWindow.zoom > 1.01) {
                        panning = true
                        startPan = Qt.point(previewWindow.panX, previewWindow.panY)
                    } else {
                        panning = false
                        startWinPos = Qt.point(previewWindow.x, previewWindow.y)
                    }
                }

                onPositionChanged: function(mouse) {
                    if (!pressed) return
                    const g = mapToGlobal(mouse.x, mouse.y)
                    const dx = g.x - pressGlobal.x
                    const dy = g.y - pressGlobal.y
                    if (panning) {
                        previewWindow.panX = startPan.x + dx
                        previewWindow.panY = startPan.y + dy
                        previewWindow.clampPan()
                    } else if (windowDismiss.floatingWindowPositioningSupported
                               && (Math.abs(dx) > 3 || Math.abs(dy) > 3)) {
                        previewWindow.manuallyMoved = true
                        if (!previewWindow.pinned) previewWindow.pinRequested()
                        previewWindow.x = Math.round(startWinPos.x + dx)
                        previewWindow.y = Math.round(startWinPos.y + dy)
                    }
                }

                onReleased: {
                    if (previewWindow.manuallyMoved) {
                        windowDismiss.ensureWindowVisible(previewWindow)
                    }
                }

                onDoubleClicked: {
                    previewWindow.applyZoom(previewWindow.zoom > 1.05 ? 1.0 : 2.0)
                }

                onWheel: function(wheel) {
                    if (wheel.angleDelta.y === 0) return
                    const factor = wheel.angleDelta.y > 0 ? 1.2 : 1.0 / 1.2
                    previewWindow.applyZoom(previewWindow.zoom * factor)
                    wheel.accepted = true
                }
            }
        }

        // Unobtrusive top-right action pill: stays hidden during a quick hover
        // over the main toolbar so small text near the corner is never obscured,
        // and reveals smoothly once the pointer enters the preview or it is pinned.
        Rectangle {
            id: actionBar
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 10
            height: 28
            width: actionRow.implicitWidth + 8
            radius: 8
            color: Qt.rgba(0.05, 0.07, 0.12, 0.84)
            border.width: 1
            border.color: ThemeColors.borderStrong
            opacity: rootHover.hovered ? 1.0 : (previewWindow.pinned || previewWindow.zoom > 1.01 ? 0.72 : 0.0)
            visible: opacity > 0.01
            Behavior on opacity { NumberAnimation { duration: 120 } }

            Row {
                id: actionRow
                anchors.centerIn: parent
                spacing: 2

                Rectangle {
                    id: zoomChip
                    visible: previewWindow.zoom > 1.01
                    height: 22
                    width: zoomLabel.implicitWidth + 10
                    anchors.verticalCenter: parent.verticalCenter
                    radius: 6
                    color: zoomResetArea.containsMouse ? ThemeColors.controlHover : "transparent"
                    Accessible.role: Accessible.Button
                    Accessible.name: I18n.t("Reset zoom")
                    Accessible.onPressAction: previewWindow.resetView()

                    Text {
                        id: zoomLabel
                        anchors.centerIn: parent
                        text: Math.round(previewWindow.zoom * 100) + "%"
                        color: ThemeColors.secondaryForeground
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: zoomResetArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: previewWindow.resetView()
                    }

                    ToolTip {
                        id: zoomTip
                        visible: zoomResetArea.containsMouse
                        delay: 420
                        text: I18n.t("Reset zoom")
                        padding: 6
                        leftPadding: 8
                        rightPadding: 8
                        contentItem: Text {
                            text: zoomTip.text
                            color: ThemeColors.foreground
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                        background: Rectangle {
                            color: ThemeColors.tooltipBg
                            radius: 6
                            border.width: 1
                            border.color: ThemeColors.tooltipBorder
                        }
                    }
                }

                ToolIconButton {
                    id: extractTextBtn
                    visible: previewWindow.canExtractText && previewWindow.sourceImage !== null
                    width: 24; height: 24
                    iconSize: 13
                    iconName: "text"
                    iconColor: ThemeColors.secondaryForeground
                    text: I18n.t("Extract text (OCR)")
                    tooltipText: text
                    onClicked: previewWindow.extractRequested()
                }

                ToolIconButton {
                    id: copyImageBtn
                    visible: previewWindow.sourceImage !== null
                             && typeof clipboard !== "undefined"
                             && typeof clipboard.setImage === "function"
                    width: 24; height: 24
                    iconSize: 13
                    iconName: copyFeedback.running ? "check" : "copy"
                    iconColor: copyFeedback.running ? ThemeColors.success : ThemeColors.secondaryForeground
                    text: copyFeedback.running ? I18n.t("Copied") : I18n.t("Copy image")
                    tooltipText: text
                    onClicked: {
                        clipboard.setImage(previewWindow.sourceImage)
                        copyFeedback.restart()
                    }
                }

                ToolIconButton {
                    id: pinPreviewBtn
                    width: 24; height: 24
                    iconSize: 13
                    iconName: previewWindow.pinned ? "pin-filled" : "pin"
                    active: previewWindow.pinned
                    text: previewWindow.pinned ? I18n.t("Unpin preview") : I18n.t("Pin preview")
                    tooltipText: text
                    onClicked: previewWindow.pinToggled()
                }

                ToolIconButton {
                    id: closePreviewBtn
                    width: 24; height: 24
                    iconSize: 12
                    iconName: "close"
                    dangerHover: true
                    text: I18n.t("Close")
                    tooltipText: text
                    onClicked: previewWindow.dismissRequested()
                }
            }
        }

        Timer {
            id: copyFeedback
            interval: 1500
        }
    }
}
