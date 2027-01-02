import QtQuick
import QtQuick.Controls
import QtQuick.Window

import TransAI


Window {
    id: mainWindow
    visible: !startHidden
    // Frameless across all platforms (Windows, Wayland, X11, macOS) so the
    // custom toolbar is the sole chrome — no double title bars or Qt CSD.
    flags: Qt.Window | Qt.FramelessWindowHint
    // Initial constraints are shared with configuration validation.
    width: setting.defaultWindowWidth
    height: setting.defaultWindowHeight
    minimumWidth: setting.minWindowWidth
    minimumHeight: setting.minWindowHeight
    title: "TransAI"

    color: "transparent"

    property bool isDraggingWindow: false
    property bool usingSystemMove: false
    property bool usingSystemResize: false
    property double systemDragStartedAt: 0
    property point manualDragPressGlobal: Qt.point(0, 0)
    property point manualDragStartPos: Qt.point(0, 0)
    property int manualResizeEdges: 0
    property point manualResizePressGlobal: Qt.point(0, 0)
    property rect manualResizeStartGeom: Qt.rect(0, 0, 0, 0)
    readonly property bool syncSystemMove: Qt.platform.os === "windows" || Qt.platform.os === "macos"
    // 置顶状态的唯一来源。按钮本身是窗口级 chrome（见下方左上角的 pinButton），
    // 翻译页与设置页共用同一枚按钮，所以状态属于窗口而不是某一页。
    property bool pinned: false
    // 指针最近一次离开窗口的时间戳（Date.now() 毫秒），-1 表示本次显示以来未离开过。
    property double lastPointerLeaveMs: -1
    // 后台静默检查发现新版本时，若窗口当前隐藏（如开机自启到托盘），待下次打开窗口时自动弹出提示。
    property bool pendingUpdatePrompt: false
    property bool positionAtCursorOnShow: false
    property string captureCommand: ""
    property bool restoreWindowOnCaptureCancel: false
    property bool trayVisible: true
    property bool quitting: false
    readonly property bool hasUpdateService: typeof updateService !== "undefined" && updateService !== null
    readonly property bool updateBlocksAutoHide: updateOverlay.shown || (hasUpdateService && updateService.downloadingOrInstalling)

    // 置顶开关：唯一写入口，窗口 flags 只在这里变更，并始终保留无边框标志。
    function applyPinned(value, persist) {
        mainWindow.pinned = value
        const baseFlags = Qt.Window | Qt.FramelessWindowHint
        mainWindow.flags = value ? (baseFlags | Qt.WindowStaysOnTopHint) : baseFlags
        Qt.callLater(function() {
            windowDismiss.applyFramelessWindowStyle(mainWindow)
        })
        if (persist && setting.windowPinned !== value) {
            setting.windowPinned = value
            setting.updateConfig()
        }
    }

    function setPinned(value) {
        applyPinned(value, true)
    }

    WindowGeometry {
        id: sizing
        host: mainWindow
        translator: appView
        resizing: mainWindow.manualResizeEdges !== 0 || windowDismiss.systemSizing
        prompting: updateOverlay.shown
        historyOpen: appView.historyOpen
    }

    SettingsWindow {
        id: settingsWindow
        shortcutRegistrar: registrar
        hotkeysSupported: shortcutManager.hotkeysSupported
        onUpdateNowRequested: {
            settingsWindow.closeSettings()
            mainWindow.showMainWindow()
            updateOverlay.openAndStartUpdate()
        }
        onSettingsClosed: appView.preconnect()
    }

    function openSettings() {
        openSettingsAt("")
    }

    function openSettingsAt(focusTarget) {
        const anchor = mainWindow.visible
            ? Qt.rect(mainWindow.x, mainWindow.y, mainWindow.width, mainWindow.height)
            : Qt.rect(0, 0, 0, 0)
        settingsWindow.open(focusTarget, anchor)
    }

    function openTranslator() {
        // Standalone SettingsWindow stays independent of the translator window.
    }

    function quitApplication() {
        quitting = true
        if (!setting.followCursor && mainWindow.visible) {
            sizing.savePosition()
        }
        sizing.flush()
        settingsWindow.allowClose = true
        settingsWindow.flushPendingSave()
        closeRegionOverlays()
        trayVisible = false
        mainWindow.hide()
        settingsWindow.hide()
        appCommandServer.stop()
        Qt.callLater(function() {
            Qt.quit()
        })
    }

    function showMainWindow() {
        closeWindowAnimation.stop()
        const wasHidden = !mainWindow.visible
        if (positionAtCursorOnShow) {
            positionAtCursorOnShow = false
            if (!mainWindow.pinned) {
                windowDismiss.positionNearCursor(mainWindow)
            }
        }
        mainWindow.opacity = 1
        lastPointerLeaveMs = -1
        mainWindow.show()
        if (wasHidden) reveal.restart()
        mainWindow.raise()
        mainWindow.requestActivate()
        windowDismiss.ensureWindowVisible(mainWindow)
        if (pendingUpdatePrompt && hasUpdateService && updateService.updateAvailable) {
            pendingUpdatePrompt = false
            updateOverlay.open()
        }
    }

    function tryAutoHide() {
        if (mainWindow.active || mainWindow.pinned || isDraggingWindow || updateBlocksAutoHide
            || appView.previewWindowActive || settingsWindow.active) {
            return
        }
        var sinceLeave = lastPointerLeaveMs < 0 ? -1 : Date.now() - lastPointerLeaveMs
        if (windowDismiss.shouldHideOnDeactivate(sinceLeave)) {
            closeWindowAnimation.start()
        }
    }

    function restoreWindowAfterCancel() {
        const shouldRestore = restoreWindowOnCaptureCancel
        restoreWindowOnCaptureCancel = false
        if (shouldRestore) {
            positionAtCursorOnShow = false
            showMainWindow()
        }
    }

    function handleApplicationCommand(command) {
        console.debug("Application command:", command)
        if (captureCommand || screenshotCapture.captureInProgress) {
            // Re-pressing a screenshot hotkey during in-app region selection
            // cancels the active overlay directly (mirrors Snipaste/WeChat).
            if ((command === "translate-screenshot" || command === "extract-text")
                && regionOverlays.length > 0) {
                closeRegionOverlays()
                screenshotCapture.cancelRegionSelection()
            }
            return
        }
        if (command === "translate-selection") {
            appView.preconnect()
            positionAtCursorOnShow = setting.followCursor && !mainWindow.visible && !mainWindow.pinned
            selectionTextProvider.requestSelectedText()
        } else if (command === "translate-screenshot" || command === "extract-text") {
            captureCommand = command
            if (command === "translate-screenshot") appView.preconnect()
            if (typeof ocrEngine !== "undefined" && ocrEngine && typeof ocrEngine.warmUp === "function") {
                ocrEngine.warmUp()
            }
            const wasVisible = mainWindow.visible
            restoreWindowOnCaptureCancel = wasVisible
            positionAtCursorOnShow = setting.followCursor && !mainWindow.pinned
            selectionTextProvider.cancelRequest()
            closeWindowAnimation.stop()
            mainWindow.visible = false
            // Zero delay when the window was already hidden; only wait for
            // compositor repaint when hiding a visible window.
            if (wasVisible) screenshotDelayTimer.restart()
            else screenshotCapture.captureInteractive()
        } else if (command === "show") {
            positionAtCursorOnShow = false
            showMainWindow()
        }
    }

    property var regionOverlays: []

    function openRegionSelection() {
        closeRegionOverlays()
        const infos = screenshotCapture.grabbedScreenInfos()
        const screens = Qt.application.screens
        for (var i = 0; i < infos.length; ++i) {
            const grabUrl = screenshotPreview.publishScreenGrab(i, screenshotCapture.grabbedScreenImage(i)).toString()
            const overlay = regionSelectorComponent.createObject(null, {
                screenIndex: i,
                imageDataUrl: grabUrl,
                previewWidth: infos[i].previewWidth,
                previewHeight: infos[i].previewHeight,
                captureMode: mainWindow.captureCommand,
                screen: screens[infos[i].screenIndex]
            })
            if (!overlay) {
                continue
            }
            overlay.accepted.connect(function(idx, x, y, w, h) {
                closeRegionOverlays()
                screenshotCapture.finishRegionSelection(idx, x, y, w, h)
            })
            overlay.canceled.connect(function() {
                closeRegionOverlays()
                screenshotCapture.cancelRegionSelection()
            })
            regionOverlays.push(overlay)
        }
        if (regionOverlays.length === 0) {
            screenshotCapture.cancelRegionSelection()
            mainWindow.openTranslator()
            appView.showScreenshotError("Screen capture is not available on this platform")
            mainWindow.showMainWindow()
        }
    }

    function closeRegionOverlays() {
        for (var i = 0; i < regionOverlays.length; ++i) {
            regionOverlays[i].destroy()
        }
        regionOverlays = []
        screenshotPreview.clearScreenGrabs()
    }

    function beginWindowDrag(globalX, globalY) {
        sizing.interrupt()
        closeWindowAnimation.stop()
        mainWindow.opacity = 1
        dragStateResetTimer.stop()
        isDraggingWindow = true
        usingSystemResize = false
        manualResizeEdges = 0
        manualDragPressGlobal = Qt.point(globalX, globalY)
        manualDragStartPos = Qt.point(mainWindow.x, mainWindow.y)
        usingSystemMove = mainWindow.startSystemMove()
        if (usingSystemMove) {
            systemDragStartedAt = Date.now()
            // On Windows/macOS the system takes ownership of the pointer grab.
            // Wayland/X11 run asynchronously; do not reset mid-drag on a timer.
            if (syncSystemMove) {
                finishWindowDrag()
            }
        }
    }

    function updateWindowDrag(globalX, globalY) {
        if (!isDraggingWindow || usingSystemMove) {
            return
        }
        mainWindow.x = Math.round(manualDragStartPos.x + (globalX - manualDragPressGlobal.x))
        mainWindow.y = Math.round(manualDragStartPos.y + (globalY - manualDragPressGlobal.y))
    }

    function beginWindowResize(edges, globalX, globalY) {
        closeWindowAnimation.stop()
        mainWindow.opacity = 1
        dragStateResetTimer.stop()
        isDraggingWindow = true
        usingSystemMove = false
        manualResizeEdges = edges
        manualResizePressGlobal = Qt.point(globalX, globalY)
        manualResizeStartGeom = Qt.rect(mainWindow.x, mainWindow.y, mainWindow.width, mainWindow.height)
        usingSystemResize = mainWindow.startSystemResize(edges)
        if (usingSystemResize) {
            systemDragStartedAt = Date.now()
            // Windows releases the QML grab and posts a native resize command.
            // Its actual sizing interval is reported by windowDismiss.
            // macOS returns false and falls through to updateWindowResize().
            if (Qt.platform.os === "windows") {
                finishWindowDrag()
            }
        }
    }

    function updateWindowResize(globalX, globalY) {
        if (!isDraggingWindow || usingSystemResize || manualResizeEdges === 0) {
            return
        }
        const dx = globalX - manualResizePressGlobal.x
        const dy = globalY - manualResizePressGlobal.y
        const minW = mainWindow.minimumWidth
        const maxW = setting.maxWindowWidth
        const minH = mainWindow.minimumHeight
        const maxH = setting.maxWindowHeight

        if (manualResizeEdges & Qt.RightEdge) {
            mainWindow.width = Math.max(minW, Math.min(maxW, Math.round(manualResizeStartGeom.width + dx)))
        } else if (manualResizeEdges & Qt.LeftEdge) {
            const newW = Math.max(minW, Math.min(maxW, Math.round(manualResizeStartGeom.width - dx)))
            mainWindow.x = Math.round(manualResizeStartGeom.x + (manualResizeStartGeom.width - newW))
            mainWindow.width = newW
        }
        if (manualResizeEdges & Qt.BottomEdge) {
            mainWindow.height = Math.max(minH, Math.min(maxH, Math.round(manualResizeStartGeom.height + dy)))
        } else if (manualResizeEdges & Qt.TopEdge) {
            const newH = Math.max(minH, Math.min(maxH, Math.round(manualResizeStartGeom.height - dy)))
            mainWindow.y = Math.round(manualResizeStartGeom.y + (manualResizeStartGeom.height - newH))
            mainWindow.height = newH
        }
    }

    function finishWindowDrag() {
        if (!isDraggingWindow) {
            return
        }
        usingSystemMove = false
        usingSystemResize = false
        manualResizeEdges = 0
        dragStateResetTimer.restart()
    }

    function cancelWindowDrag() {
        // On Wayland/X11, handing pointer grab to the compositor immediately
        // cancels the originating MouseArea while the move/resize is still
        // active; only finish immediately for manual fallback drags/resizes.
        if (usingSystemMove || usingSystemResize) {
            return
        }
        finishWindowDrag()
    }

    GlobalShortcutManager {
        id: shortcutManager
        onShortcutActivated: actionId => mainWindow.handleApplicationCommand(actionId)
        onShortcutRegisterFailed: (actionId, reason) => console.warn("Shortcut registration failed", actionId, reason)
    }

    ScreenshotCaptureService {
        id: screenshotCapture
        onImageCaptured: function(image) {
            screenshotDelayTimer.stop()
            const command = mainWindow.captureCommand
            mainWindow.captureCommand = ""
            mainWindow.restoreWindowOnCaptureCancel = false
            mainWindow.openTranslator()
            if (command === "extract-text") appView.startTextExtraction(image)
            else appView.startScreenshotTranslation(image)
            mainWindow.showMainWindow()
        }
        onCaptureCanceled: {
            screenshotDelayTimer.stop()
            mainWindow.captureCommand = ""
            mainWindow.restoreWindowAfterCancel()
        }
        onCaptureFailed: function(reason) {
            screenshotDelayTimer.stop()
            mainWindow.captureCommand = ""
            mainWindow.restoreWindowOnCaptureCancel = false
            mainWindow.openTranslator()
            appView.showScreenshotError(reason)
            mainWindow.showMainWindow()
        }
        onRegionSelectionRequested: {
            mainWindow.openRegionSelection()
        }
    }

    Component {
        id: regionSelectorComponent
        RegionSelectorWindow {}
    }

    Timer {
        id: screenshotDelayTimer
        // Windows DWM hides frameless windows within 2-3 vsync frames (~50ms);
        // keep 150ms on Linux/macOS where compositors (KWin/Picom) may fade out.
        interval: Qt.platform.os === "windows" ? 65 : 150
        repeat: false
        onTriggered: screenshotCapture.captureInteractive()
    }

    Timer {
        id: selectionWarmUpTimer
        interval: 150
        repeat: false
        onTriggered: {
            if (typeof selectionTextProvider.warmUp === "function") {
                selectionTextProvider.warmUp()
            }
        }
    }

    Timer {
        id: ocrWarmUpTimer
        interval: 1500
        repeat: false
        onTriggered: {
            if (typeof ocrEngine !== "undefined" && ocrEngine && ocrEngine.available
                && typeof ocrEngine.warmUp === "function"
                && setting.screenshotTranslateMode !== "vision") {
                ocrEngine.warmUp()
            }
        }
    }

    SelectionTextProvider {
        id: selectionTextProvider
        onSelectedTextReady: function(text) {
            mainWindow.openTranslator()
            appView.translateSelection(text)
            mainWindow.showMainWindow()
        }
        onSelectedTextFailed: function(reason, permissionRequired) {
            mainWindow.openTranslator()
            appView.showManualInput(permissionRequired ? reason : "")
            mainWindow.showMainWindow()
            appView.focusInput()
        }
    }

    Connections {
        target: appCommandServer
        function onCommandReceived(command) {
            mainWindow.handleApplicationCommand(command)
        }
    }

    Connections {
        target: mainWindow.hasUpdateService ? updateService : null
        function onAutoUpdatePromptRequested() {
            if (mainWindow.visible) {
                updateOverlay.open()
            } else {
                mainWindow.pendingUpdatePrompt = true
            }
        }
        function onTrayCheckFinished(status, detail) {
            if (status === "update-available") {
                mainWindow.pendingUpdatePrompt = false
                mainWindow.showMainWindow()
                updateOverlay.open()
            } else if (status === "up-to-date") {
                if (trayLoader.item) {
                    trayLoader.item.notify("TransAI", I18n.t("You're already on the latest version (v%1)", detail))
                }
            } else if (status === "error") {
                if (trayLoader.item) {
                    trayLoader.item.notify(I18n.t("Update check failed"), I18n.t(detail))
                }
            }
        }
        function onReadyToRestartForUpdate() {
            mainWindow.quitApplication()
        }
    }

    Timer {
        id: startupUpdateCheckTimer
        interval: 2000
        repeat: false
        onTriggered: {
            if (mainWindow.hasUpdateService && setting.autoCheckUpdates) {
                updateService.checkForUpdates(true)
            }
        }
    }

    Connections {
        target: globalClickMonitor
        function onLeftButtonPressed() {
            // A fresh physical left-press well after an async system move/resize
            // began proves the previous grab already ended (BTN_LEFT was released).
            if (mainWindow.isDraggingWindow
                && (mainWindow.usingSystemMove || mainWindow.usingSystemResize)
                && Date.now() - mainWindow.systemDragStartedAt > 150) {
                mainWindow.isDraggingWindow = false
                mainWindow.usingSystemMove = false
                mainWindow.usingSystemResize = false
                mainWindow.manualResizeEdges = 0
            }
            if (!mainWindow.visible || windowHover.hovered || appView.previewWindowHovered
                || mainWindow.pinned || isDraggingWindow || updateBlocksAutoHide
                || settingsWindow.active) {
                return
            }
            outsideClickCheckTimer.restart()
        }
    }

    Timer {
        id: outsideClickCheckTimer
        interval: 120
        repeat: false
        onTriggered: {
            if (!mainWindow.visible || windowHover.hovered || appView.previewWindowHovered
                || mainWindow.pinned || isDraggingWindow || updateBlocksAutoHide
                || settingsWindow.active) {
                return
            }
            const sincePress = windowDismiss.msecsSinceLastWindowPress()
            if (sincePress >= 0 && sincePress < 250) {
                return
            }
            closeWindowAnimation.start()
        }
    }

    QtObject {
        id: registrar
        property string lastError: ""

        function setShortcut(actionId, shortcut) {
            lastError = ""
            if (shortcut.length === 0) {
                shortcutManager.unregisterShortcut(actionId)
                return true
            }
            const registered = shortcutManager.registerShortcut(actionId, shortcut)
            if (!registered) {
                lastError = shortcutManager.lastError
            }
            return registered
        }
    }

    Component.onCompleted: {
        sizing.initialize()
        if (setting.windowPinned) {
            applyPinned(true, false)
        }
        settingsWindow.hotkeys.load(true)
        appView.preconnect()
        selectionWarmUpTimer.start()
        ocrWarmUpTimer.start()
        if (initialCommand.length > 0) {
            Qt.callLater(function() {
                mainWindow.handleApplicationCommand(initialCommand)
            })
        }
        if (setting.autoCheckUpdates) {
            startupUpdateCheckTimer.start()
        }
    }

    ParallelAnimation {
        id: reveal
        NumberAnimation { target: windowFrame; property: "opacity"; from: 0.3; to: 1; duration: 120 }
        NumberAnimation { target: windowFrame; property: "scale"; from: 0.985; to: 1; duration: 120; easing.type: Easing.OutQuad }
    }

    Timer {
        id: dragStateResetTimer
        interval: 120
        repeat: false
        onTriggered: {
            isDraggingWindow = false
            usingSystemMove = false
            usingSystemResize = false
            manualResizeEdges = 0
            windowDismiss.ensureWindowVisible(mainWindow)
            sizing.savePosition()
            tryAutoHide()
        }
    }

    SequentialAnimation {
        id: closeWindowAnimation

        NumberAnimation {
            target: mainWindow
            property: "opacity"
            to: 0
            duration: 100
            easing.type: Easing.OutQuad
        }

        ScriptAction {
            script: {
                mainWindow.visible = false
                mainWindow.opacity = 1
            }
        }
    }

    onClosing: {
        if (!setting.followCursor && mainWindow.visible) {
            sizing.savePosition()
        }
        sizing.flush()
        settingsWindow.flushPendingSave()
    }

    onActiveChanged: {
        if (quitting) return
        if (active) {
            closeWindowAnimation.stop()
            mainWindow.opacity = 1
            mainWindow.visible = true
        } else {
            if (isDraggingWindow && (usingSystemMove || usingSystemResize)
                && Date.now() - systemDragStartedAt > 250) {
                isDraggingWindow = false
                usingSystemMove = false
                usingSystemResize = false
                manualResizeEdges = 0
            }
            tryAutoHide()
        }
    }

    component ResizeHandle: MouseArea {
        property int edges: 0
        acceptedButtons: Qt.LeftButton
        onPressed: function(mouse) {
            const g = mapToGlobal(mouse.x, mouse.y)
            mainWindow.beginWindowResize(edges, g.x, g.y)
        }
        onPositionChanged: function(mouse) {
            if (!pressed) return
            const g = mapToGlobal(mouse.x, mouse.y)
            mainWindow.updateWindowResize(g.x, g.y)
        }
        onReleased: mainWindow.finishWindowDrag()
        onCanceled: mainWindow.cancelWindowDrag()
        onDoubleClicked: {
            if (edges & Qt.BottomEdge) {
                sizing.resetAutoHeight()
            }
        }
    }

    // Visual frame with rounded corners on transparent compositors
    // (Wayland / macOS; propagated to AppBackground and page headers because
    // Item.clip only clips rectangularly) and a subtle 1px hairline border.
    Rectangle {
        id: windowFrame
        anchors.fill: parent
        radius: windowDismiss.useTransparentRoundedWindow ? 12 : 0
        color: "transparent"
        clip: true
        focus: true

        HoverHandler {
            id: windowHover
            onHoveredChanged: {
                if (!hovered) {
                    mainWindow.lastPointerLeaveMs = Date.now()
                } else if (mainWindow.isDraggingWindow
                           && (mainWindow.usingSystemMove || mainWindow.usingSystemResize)
                           && Date.now() - mainWindow.systemDragStartedAt > 80) {
                    // Compositor returned the pointer to our surface after an
                    // async Wayland/X11 move or resize grab finished.
                    mainWindow.finishWindowDrag()
                }
            }
        }

        Shortcut {
            sequences: ["Ctrl+,", "Meta+,"]
            enabled: !updateOverlay.shown
            onActivated: mainWindow.openSettings()
        }

        Shortcut {
            sequences: ["Ctrl+Shift+P", "Meta+Shift+P"]
            enabled: !updateOverlay.shown
            onActivated: mainWindow.setPinned(!mainWindow.pinned)
        }

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape) {
                if (updateOverlay.shown) {
                    updateOverlay.dismiss()
                } else if (appView.dismissPopups()) {
                    // Close open in-window popups first.
                } else {
                    closeWindowAnimation.start()
                }
                event.accepted = true
            }
        }

        // Background drag fallback for any unclaimed blank surface.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton

            onPressed: function(mouse) {
                const g = mapToGlobal(mouse.x, mouse.y)
                mainWindow.beginWindowDrag(g.x, g.y)
            }
            onPositionChanged: function(mouse) {
                if (!pressed) return
                const g = mapToGlobal(mouse.x, mouse.y)
                mainWindow.updateWindowDrag(g.x, g.y)
            }
            onReleased: mainWindow.finishWindowDrag()
            onCanceled: mainWindow.cancelWindowDrag()
        }

        Loader {
            id: trayLoader
            active: !["offscreen", "minimal", "dummy"].includes(Qt.platform.pluginName)
            sourceComponent: AppTray {
                visible: mainWindow.trayVisible
                hotkeysSupported: shortcutManager.hotkeysSupported
                onCommand: name => mainWindow.handleApplicationCommand(name)
                onToggleWindow: {
                    if (mainWindow.visible && mainWindow.active) {
                        closeWindowAnimation.start()
                    } else {
                        mainWindow.handleApplicationCommand("show")
                    }
                }
                onOpenSettings: {
                    mainWindow.openSettingsAt("")
                }
                onCheckForUpdates: {
                    if (mainWindow.hasUpdateService) updateService.checkForUpdatesFromTray()
                }
                onQuitRequested: mainWindow.quitApplication()
            }
        }

        AppView {
            id: appView
            anchors.fill: parent
            cornerRadius: windowFrame.radius
            nativeGlass: windowDismiss.nativeGlass
            onDesiredWindowHeightChanged: sizing.fitSoon()
            onSessionStarted: sizing.beginSession()
            onCopyAndCloseRequested: closeWindowAnimation.start()
            onCancelPendingSelection: selectionTextProvider.cancelRequest()
            onDragStarted: function(gx, gy) { mainWindow.beginWindowDrag(gx, gy) }
            onDragMoved: function(gx, gy) { mainWindow.updateWindowDrag(gx, gy) }
            onDragEnded: mainWindow.finishWindowDrag()
            onDragCanceled: mainWindow.cancelWindowDrag()
            onScreenshotRequested: mainWindow.handleApplicationCommand("translate-screenshot")
            onSettingClicked: target => mainWindow.openSettingsAt(target)
        }

        UpdatePromptOverlay {
            id: updateOverlay
            z: 40
            cornerRadius: windowFrame.radius
        }

        // Window-level top-left pin toggle (shared by translation & settings pages).
        ToolIconButton {
            id: pinButton
            z: 20
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.leftMargin: 6
            anchors.topMargin: 6
            iconName: mainWindow.pinned ? "pin-filled" : "pin"
            active: mainWindow.pinned
            text: mainWindow.pinned ? I18n.t("Unpin window") : I18n.t("Pin window")
            tooltipText: text + (Qt.platform.os === "macos" ? " (⌘⇧P)" : " (Ctrl+Shift+P)")
            onClicked: mainWindow.setPinned(!mainWindow.pinned)
        }

        // Window-level top-right close button (sole close chrome across all pages).
        ToolIconButton {
            id: windowCloseButton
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
            onClicked: closeWindowAnimation.start()
        }

        // Subtle outer border (skipped on Win11 where DWM renders a native
        // rounded border + drop shadow).
        Rectangle {
            z: 50
            anchors.fill: parent
            radius: windowFrame.radius
            color: "transparent"
            border.width: windowDismiss.usesNativeBorder ? 0 : 1
            border.color: ThemeColors.borderStrong
        }

        // 8-way resize handles (native on Windows/Wayland/X11, manual
        // global-coordinate fallback on macOS and WMs without system resize).
        // Top corners stay within 5x5 so pinButton and windowCloseButton stay
        // completely unobstructed.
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
