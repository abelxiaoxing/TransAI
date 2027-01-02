import QtQuick
import QtQuick.Window

// Translator window geometry policy. Only explicit user drags/resizes write
// preferences; animation frames, screen clamping and content changes never do.
Item {
    id: geometry
    visible: false
    required property Window host
    required property Item translator
    required property bool resizing
    required property bool prompting
    property bool historyOpen: false
    property bool initialized: false
    property bool manualHeight: false
    property rect target: Qt.rect(0, 0, 0, 0)
    property rect origin: Qt.rect(0, 0, 0, 0)
    property real progress: 0
    property int promptHeight: 0
    property int historySavedHeight: 0
    property bool newSession: false
    property bool fitPending: false

    function initialize() {
        // Keep the user's preferred width, but always start with content-fitted
        // height so a stale large windowHeight never blocks the screen with
        // empty space. Manual height drags still stick for the current session.
        manualHeight = false
        initialized = true
        resizeTo(setting.windowWidth || setting.defaultWindowWidth,
                 fittedHeight(), false)
        if (setting.hasWindowPosition && !setting.followCursor && windowDismiss.followCursorSupported) {
            windowDismiss.restoreWindowPosition(host, setting.windowX, setting.windowY)
        }
    }

    function fittedHeight() {
        const area = windowDismiss.availableGeometry(host)
        return Math.max(setting.minWindowHeight, Math.min(translator.desiredWindowHeight, Math.round(area.height * 0.7)))
    }

    function resizeTo(w, h, animate, position) {
        const area = windowDismiss.availableGeometry(host)
        const width = Math.max(setting.minWindowWidth, Math.min(w, area.width, setting.maxWindowWidth))
        const height = Math.max(setting.minWindowHeight, Math.min(h, area.height, setting.maxWindowHeight))
        const x = Math.max(area.x, Math.min(position ? position.x : host.x, area.x + area.width - width))
        const y = Math.max(area.y, Math.min(position ? position.y : host.y, area.y + area.height - height))
        const next = Qt.rect(x, y, width, height)
        if (motion.running && target === next) return
        motion.stop()
        origin = Qt.rect(host.x, host.y, host.width, host.height)
        target = next
        if (origin === next) return
        if (animate && host.visible) motion.restart()
        else apply(1)
    }

    function apply(t) {
        function mix(a, b) { return Math.round(a + (b - a) * t) }
        windowDismiss.setWindowGeometry(host, Qt.rect(mix(origin.x, target.x), mix(origin.y, target.y),
                                                     mix(origin.width, target.width), mix(origin.height, target.height)))
    }
    onProgressChanged: apply(progress)
    NumberAnimation {
        id: motion
        target: geometry
        property: "progress"
        from: 0; to: 1
        duration: 150
        easing.type: Easing.OutCubic
        onFinished: if (geometry.fitPending) geometry.fitSoon()
    }

    function targetWidth() {
        return setting.windowWidth || (translator.screenshotTranslation ? 480 : setting.defaultWindowWidth)
    }

    function snapToContent() {
        if (!initialized || prompting || historyOpen || resizing || manualHeight) return
        motion.stop()
        fitTimer.stop()
        fitPending = false
        newSession = false
        const width = targetWidth()
        resizeTo(width, fittedHeight(), false)
        // Re-check once in case changing width (e.g. 440 <-> 480) changed text wrapping.
        const settledHeight = fittedHeight()
        if (settledHeight !== host.height) {
            resizeTo(width, settledHeight, false)
        }
    }

    function fitSoon() {
        if (!initialized || prompting || historyOpen || resizing || manualHeight) return
        fitPending = true
        if (!motion.running && !fitTimer.running) fitTimer.start()
    }
    function beginSession() {
        // Always return to content-fitted height on a new translation so short
        // results never leave a large blank block covering the screen.
        manualHeight = false
        if (!initialized || prompting || historyOpen || resizing) {
            newSession = true
            return
        }
        if (!host.visible) {
            // Snap synchronously before showMainWindow() so the window never
            // pops up at the previous session's tall height and near-cursor
            // placement uses the actual compact size.
            snapToContent()
            return
        }
        // Already visible: interrupt any stale growth animation and start
        // shrinking immediately to the compact baseline instead of waiting for
        // fitTimer's streaming debounce.
        motion.stop()
        fitTimer.stop()
        fitPending = false
        newSession = false
        resizeTo(targetWidth(), fittedHeight(), true)
    }
    function resetAutoHeight() {
        if (!initialized) return
        manualHeight = false
        setting.windowHeight = 0
        save.restart()
        newSession = true
        fitSoon()
    }
    Timer {
        id: fitTimer
        interval: 45
        onTriggered: {
            if (prompting || historyOpen || resizing || manualHeight || motion.running) return
            fitPending = false
            const height = geometry.fittedHeight()
            const width = geometry.targetWidth()
            // Avoid oscillation as the stream wraps lines. Shrinking is fine
            // on a new request or when the user collapses/edits the source.
            if (newSession || !translator.statusBusy || height > host.height)
                geometry.resizeTo(width, height, true)
            newSession = false
        }
    }

    onPromptingChanged: {
        if (!initialized) return
        if (prompting) {
            promptHeight = motion.running ? target.height : host.height
            resizeTo(host.width, Math.max(420, promptHeight), false)
        } else {
            resizeTo(host.width, promptHeight, false)
            fitSoon()
        }
    }
    onHistoryOpenChanged: {
        if (!initialized || prompting) return
        if (historyOpen) {
            const currentH = motion.running ? target.height : host.height
            const area = windowDismiss.availableGeometry(host)
            const desiredH = Math.min(380, Math.round(area.height * 0.7))
            if (currentH < desiredH) {
                historySavedHeight = currentH
                resizeTo(host.width, desiredH, true)
            } else {
                historySavedHeight = 0
            }
        } else if (historySavedHeight > 0) {
            const restoreH = historySavedHeight
            historySavedHeight = 0
            if (manualHeight) resizeTo(host.width, restoreH, true)
            else fitSoon()
        }
    }
    function interrupt() {
        motion.stop()
        fitTimer.stop()
    }
    onResizingChanged: {
        if (resizing) interrupt()
        else fitSoon()
    }
    function savePosition() {
        if (!initialized || !windowDismiss.followCursorSupported) return
        if (setting.hasWindowPosition && setting.windowX === host.x && setting.windowY === host.y) return
        setting.windowX = host.x
        setting.windowY = host.y
        setting.hasWindowPosition = true
        save.restart()
    }
    function saveManual(widthChanged) {
        if (!initialized || !resizing || prompting) return
        if (widthChanged) {
            setting.windowWidth = host.width
        } else {
            manualHeight = true
            setting.windowHeight = host.height
        }
        save.restart()
    }
    function flush() {
        if (save.running) {
            save.stop()
            setting.updateConfig()
        }
    }
    Timer { id: save; interval: 400; onTriggered: setting.updateConfig() }
    Connections {
        target: geometry.host
        function onWidthChanged() { geometry.saveManual(true) }
        function onHeightChanged() { geometry.saveManual(false) }
        function onScreenChanged() {
            if (geometry.initialized) geometry.fitSoon()
        }
    }
}
