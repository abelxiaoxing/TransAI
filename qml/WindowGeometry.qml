import QtQuick
import QtQuick.Window

// One native window, two size policies. Only an explicit resize gesture may
// write preferences; animation frames, screen clamping and content never do.
Item {
    id: geometry
    visible: false
    required property Window host
    required property Item translator
    required property bool inSettings
    required property bool resizing
    required property bool prompting
    property bool historyOpen: false
    property bool initialized: false
    property bool manualHeight: false
    property rect savedTranslation: Qt.rect(0, 0, 0, 0)
    property rect target: Qt.rect(0, 0, 0, 0)
    property rect origin: Qt.rect(0, 0, 0, 0)
    property real progress: 0
    property int promptHeight: 0
    property int historySavedHeight: 0
    property bool newSession: false
    property bool fitPending: false

    function initialize() {
        manualHeight = setting.windowHeight > 0
        initialized = true
        resizeTo(setting.windowWidth || setting.defaultWindowWidth,
                 setting.windowHeight || fittedHeight(), false)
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

    function enterSettings() {
        flush()
        savedTranslation = motion.running ? target : Qt.rect(host.x, host.y, host.width, host.height)
        const area = windowDismiss.availableGeometry(host)
        resizeTo(setting.settingsWindowWidth || 620,
                 setting.settingsWindowHeight || Math.min(760, Math.floor(area.height * 0.9)), true)
    }

    function leaveSettings() {
        flush()
        resizeTo(savedTranslation.width, savedTranslation.height, true, savedTranslation)
        fitSoon()
    }

    function fitSoon() {
        if (!initialized || inSettings || prompting || historyOpen || resizing || manualHeight) return
        fitPending = true
        if (!motion.running && !fitTimer.running) fitTimer.start()
    }
    function beginSession() {
        manualHeight = false
        newSession = true
        fitSoon()
    }
    Timer {
        id: fitTimer
        interval: 45
        onTriggered: {
            if (inSettings || prompting || historyOpen || resizing || manualHeight || motion.running) return
            fitPending = false
            const height = geometry.fittedHeight()
            const width = setting.windowWidth || (translator.screenshotTranslation ? 480 : setting.defaultWindowWidth)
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
        if (!initialized || inSettings || prompting) return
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
    function saveManual(widthChanged) {
        if (!initialized || !resizing || prompting) return
        if (inSettings) {
            if (widthChanged) setting.settingsWindowWidth = host.width
            else setting.settingsWindowHeight = host.height
        } else if (widthChanged) {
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
