import QtQuick
import QtQuick.Controls
import QtQuick.Window

import TransAI
import "."

// Standalone Obsidian dark-glass Settings window. Completely independent of
// the transient translator popup: never auto-hides on focus loss or outside
// clicks, keeps its own persisted dimensions, and has a clean chrome bar
// without pin or back buttons.
Window {
    id: settingsWindow

    property QtObject shortcutRegistrar: null
    property bool hotkeysSupported: true
    property alias hotkeys: settingView.hotkeys
    property bool nativeGlass: false
    property bool initializedGeometry: false
    property bool allowClose: false
    property bool isDraggingWindow: false
    property bool usingSystemMove: false
    property bool usingSystemResize: false
    property int manualResizeEdges: 0
    property point manualDragPressGlobal: Qt.point(0, 0)
    property point manualDragStartPos: Qt.point(0, 0)
    property point manualResizePressGlobal: Qt.point(0, 0)
    property rect manualResizeStartGeom: Qt.rect(0, 0, 0, 0)
    readonly property bool syncSystemMove: Qt.platform.os === "windows" || Qt.platform.os === "macos"

    signal updateNowRequested()
    signal settingsClosed()

    visible: false
    // Break Qt Quick's automatic transientParent link to the enclosing mainWindow
    // so Windows does not treat Settings as an owned window that jumps to the top
    // whenever the translator window is raised, activated, or pinned.
    transientParent: null
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: I18n.t("Settings") + " — TransAI"
    minimumWidth: 460
    minimumHeight: 420
    width: 620
    height: 700

    function open(focusTarget, anchorRect) {
        settingView.reload()
        if (!initializedGeometry) {
            initializedGeometry = true
            const area = windowDismiss.availableGeometry(settingsWindow)
            const w = Math.max(minimumWidth, Math.min(setting.settingsWindowWidth || 620, area.width > 0 ? area.width : 620, setting.maxWindowWidth))
            const h = Math.max(minimumHeight, Math.min(setting.settingsWindowHeight || Math.min(760, Math.floor((area.height > 0 ? area.height : 800) * 0.9)), area.height > 0 ? area.height : 760, setting.maxWindowHeight))
            if (area.width > 0 && area.height > 0) {
                var x = area.x + Math.max(0, Math.round((area.width - w) / 2))
                var y = area.y + Math.max(0, Math.round((area.height - h) / 2))
                if (anchorRect && anchorRect.width > 0 && anchorRect.height > 0) {
                    const anchorCenterX = anchorRect.x + anchorRect.width / 2
                    const anchorCenterY = anchorRect.y + anchorRect.height / 2
                    const anchorOnArea = anchorCenterX >= area.x && anchorCenterX <= area.x + area.width
                                      && anchorCenterY >= area.y && anchorCenterY <= area.y + area.height
                    if (anchorOnArea) {
                        const gap = 12
                        const rightSpace = (area.x + area.width) - (anchorRect.x + anchorRect.width)
                        const leftSpace = anchorRect.x - area.x
                        if (rightSpace >= w + gap) {
                            x = Math.max(area.x, Math.min(anchorRect.x + anchorRect.width + gap, area.x + area.width - w))
                            y = Math.max(area.y, Math.min(anchorRect.y, area.y + area.height - h))
                        } else if (leftSpace >= w + gap) {
                            x = Math.max(area.x, Math.min(anchorRect.x - w - gap, area.x + area.width - w))
                            y = Math.max(area.y, Math.min(anchorRect.y, area.y + area.height - h))
                        }
                    }
                }
                windowDismiss.setWindowGeometry(settingsWindow, Qt.rect(x, y, w, h))
            } else {
                settingsWindow.width = w
                settingsWindow.height = h
            }
        }
        settingsWindow.show()
        settingsWindow.raise()
        settingsWindow.requestActivate()
        windowFrame.forceActiveFocus()
        windowDismiss.ensureWindowVisible(settingsWindow)
        Qt.callLater(function() {
            settingsWindow.nativeGlass = windowDismiss.applyGlassWindowStyle(settingsWindow)
        })
        settingView.focusSection(focusTarget || "")
    }

    function closeSettings() {
        if (!visible) return
        settingView.hotkeys.releaseFocus()
        flushPendingSave()
        hide()
        settingsClosed()
    }

    function flushPendingSave() {
        if (sizeSaveTimer.running) {
            sizeSaveTimer.stop()
            setting.updateConfig()
        }
        settingView.flushPendingSave()
    }

    function beginWindowDrag(globalX, globalY) {
        isDraggingWindow = true
        usingSystemResize = false
        manualResizeEdges = 0
        manualDragPressGlobal = Qt.point(globalX, globalY)
        manualDragStartPos = Qt.point(settingsWindow.x, settingsWindow.y)
        usingSystemMove = settingsWindow.startSystemMove()
        if (usingSystemMove && syncSystemMove) {
            finishWindowDrag()
        }
    }

    function updateWindowDrag(globalX, globalY) {
        if (!isDraggingWindow || usingSystemMove) return
        settingsWindow.x = Math.round(manualDragStartPos.x + (globalX - manualDragPressGlobal.x))
        settingsWindow.y = Math.round(manualDragStartPos.y + (globalY - manualDragPressGlobal.y))
    }

    function beginWindowResize(edges, globalX, globalY) {
        isDraggingWindow = true
        usingSystemMove = false
        manualResizeEdges = edges
        manualResizePressGlobal = Qt.point(globalX, globalY)
        manualResizeStartGeom = Qt.rect(settingsWindow.x, settingsWindow.y, settingsWindow.width, settingsWindow.height)
        usingSystemResize = settingsWindow.startSystemResize(edges)
        if (usingSystemResize && Qt.platform.os === "windows") {
            finishWindowDrag()
        }
    }

    function updateWindowResize(globalX, globalY) {
        if (!isDraggingWindow || usingSystemResize || manualResizeEdges === 0) return
        const dx = globalX - manualResizePressGlobal.x
        const dy = globalY - manualResizePressGlobal.y
        const minW = settingsWindow.minimumWidth
        const maxW = setting.maxWindowWidth
        const minH = settingsWindow.minimumHeight
        const maxH = setting.maxWindowHeight

        if (manualResizeEdges & Qt.RightEdge) {
            settingsWindow.width = Math.max(minW, Math.min(maxW, Math.round(manualResizeStartGeom.width + dx)))
        } else if (manualResizeEdges & Qt.LeftEdge) {
            const newW = Math.max(minW, Math.min(maxW, Math.round(manualResizeStartGeom.width - dx)))
            settingsWindow.x = Math.round(manualResizeStartGeom.x + (manualResizeStartGeom.width - newW))
            settingsWindow.width = newW
        }
        if (manualResizeEdges & Qt.BottomEdge) {
            settingsWindow.height = Math.max(minH, Math.min(maxH, Math.round(manualResizeStartGeom.height + dy)))
        } else if (manualResizeEdges & Qt.TopEdge) {
            const newH = Math.max(minH, Math.min(maxH, Math.round(manualResizeStartGeom.height - dy)))
            settingsWindow.y = Math.round(manualResizeStartGeom.y + (manualResizeStartGeom.height - newH))
            settingsWindow.height = newH
        }
    }

    function finishWindowDrag() {
        if (!isDraggingWindow) return
        isDraggingWindow = false
        usingSystemMove = false
        usingSystemResize = false
        manualResizeEdges = 0
        windowDismiss.ensureWindowVisible(settingsWindow)
    }

    function cancelWindowDrag() {
        if (usingSystemMove || usingSystemResize) return
        finishWindowDrag()
    }

    onActiveChanged: {
        if (active && !activeFocusItem) {
            windowFrame.forceActiveFocus()
        }
    }

    onClosing: function(close) {
        if (allowClose) {
            flushPendingSave()
            close.accepted = true
            return
        }
        // Hide instead of destroying so reopening is instant and never exits the tray app.
        close.accepted = false
        closeSettings()
    }

    onWidthChanged: {
        if (initializedGeometry && visible) {
            setting.settingsWindowWidth = width
            sizeSaveTimer.restart()
        }
    }

    onHeightChanged: {
        if (initializedGeometry && visible) {
            setting.settingsWindowHeight = height
            sizeSaveTimer.restart()
        }
    }

    Timer {
        id: sizeSaveTimer
        interval: 400
        repeat: false
        onTriggered: setting.updateConfig()
    }

    component ResizeHandle: MouseArea {
        property int edges: 0
        acceptedButtons: Qt.LeftButton
        onPressed: function(mouse) {
            const g = mapToGlobal(mouse.x, mouse.y)
            settingsWindow.beginWindowResize(edges, g.x, g.y)
        }
        onPositionChanged: function(mouse) {
            if (!pressed) return
            const g = mapToGlobal(mouse.x, mouse.y)
            settingsWindow.updateWindowResize(g.x, g.y)
        }
        onReleased: settingsWindow.finishWindowDrag()
        onCanceled: settingsWindow.cancelWindowDrag()
    }

    Rectangle {
        id: windowFrame
        anchors.fill: parent
        radius: windowDismiss.useTransparentRoundedWindow ? 12 : 0
        color: "transparent"
        clip: true
        focus: true

        Shortcut {
            sequences: ["Ctrl+,", "Meta+,", "Ctrl+W", "Meta+W"]
            context: Qt.WindowShortcut
            onActivated: settingsWindow.closeSettings()
        }

        Shortcut {
            sequences: ["Escape"]
            context: Qt.WindowShortcut
            enabled: settingsWindow.visible && !settingView.hotkeys.recording && !settingView.modelPopupOpen
            onActivated: settingsWindow.closeSettings()
        }

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape && !settingView.hotkeys.recording && !settingView.modelPopupOpen) {
                settingsWindow.closeSettings()
                event.accepted = true
            }
        }

        SettingView {
            id: settingView
            anchors.fill: parent
            cornerRadius: windowFrame.radius
            nativeGlass: settingsWindow.nativeGlass
            shortcutRegistrar: settingsWindow.shortcutRegistrar
            hotkeysSupported: settingsWindow.hotkeysSupported
            onDragStarted: function(gx, gy) { settingsWindow.beginWindowDrag(gx, gy) }
            onDragMoved: function(gx, gy) { settingsWindow.updateWindowDrag(gx, gy) }
            onDragEnded: settingsWindow.finishWindowDrag()
            onDragCanceled: settingsWindow.cancelWindowDrag()
            onUpdateNowRequested: settingsWindow.updateNowRequested()
        }

        // Clean top-right close button (sole window chrome for Settings).
        ToolIconButton {
            id: closeButton
            z: 20
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.rightMargin: 6
            anchors.topMargin: 6
            iconName: "close"
            iconSize: 13
            dangerHover: true
            text: I18n.t("Close")
            tooltipText: I18n.t("Close")
            onClicked: settingsWindow.closeSettings()
        }

        Rectangle {
            z: 50
            anchors.fill: parent
            radius: windowFrame.radius
            color: "transparent"
            border.width: windowDismiss.usesNativeBorder ? 0 : 1
            border.color: ThemeColors.borderStrong
        }

        Item {
            id: resizeHandles
            z: 60
            anchors.fill: parent
            readonly property int edge: 4
            readonly property int topCorner: 5
            readonly property int bottomCorner: 10

            ResizeHandle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.leftMargin: resizeHandles.topCorner; anchors.rightMargin: resizeHandles.topCorner
                height: resizeHandles.edge
                cursorShape: Qt.SizeVerCursor
                edges: Qt.TopEdge
            }
            ResizeHandle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                anchors.leftMargin: resizeHandles.bottomCorner; anchors.rightMargin: resizeHandles.bottomCorner
                height: resizeHandles.edge
                cursorShape: Qt.SizeVerCursor
                edges: Qt.BottomEdge
            }
            ResizeHandle {
                anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.topMargin: resizeHandles.topCorner; anchors.bottomMargin: resizeHandles.bottomCorner
                width: resizeHandles.edge
                cursorShape: Qt.SizeHorCursor
                edges: Qt.LeftEdge
            }
            ResizeHandle {
                anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.topMargin: resizeHandles.topCorner; anchors.bottomMargin: resizeHandles.bottomCorner
                width: resizeHandles.edge
                cursorShape: Qt.SizeHorCursor
                edges: Qt.RightEdge
            }
            ResizeHandle {
                anchors.left: parent.left; anchors.top: parent.top
                width: resizeHandles.topCorner; height: resizeHandles.topCorner
                cursorShape: Qt.SizeFDiagCursor
                edges: Qt.TopEdge | Qt.LeftEdge
            }
            ResizeHandle {
                anchors.right: parent.right; anchors.top: parent.top
                width: resizeHandles.topCorner; height: resizeHandles.topCorner
                cursorShape: Qt.SizeBDiagCursor
                edges: Qt.TopEdge | Qt.RightEdge
            }
            ResizeHandle {
                anchors.left: parent.left; anchors.bottom: parent.bottom
                width: resizeHandles.bottomCorner; height: resizeHandles.bottomCorner
                cursorShape: Qt.SizeBDiagCursor
                edges: Qt.BottomEdge | Qt.LeftEdge
            }
            ResizeHandle {
                anchors.right: parent.right; anchors.bottom: parent.bottom
                width: resizeHandles.bottomCorner; height: resizeHandles.bottomCorner
                cursorShape: Qt.SizeFDiagCursor
                edges: Qt.BottomEdge | Qt.RightEdge
            }
        }
    }
}
