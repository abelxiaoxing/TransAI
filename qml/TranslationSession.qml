import QtQuick
import TransAI

// One owner for all producers. The task describes user intent, not the
// current producer: a screenshot translation can move from vision to OCR to
// text, whereas extraction terminates at the first successful recognition.
Item {
    id: session
    visible: false
    enum Task { Text, Screenshot, Extract }
    enum Phase { Ready, Recognizing, Translating, Cached, Stopped, Failed, Incomplete }

    property int task: TranslationSession.Text
    property int phase: TranslationSession.Ready
    readonly property bool busy: phase === TranslationSession.Recognizing || phase === TranslationSession.Translating
    property string output: ""
    property string rawError: ""
    property string cacheHitKey: ""
    property var activeRequest: null
    // Keep the original QImage in a direct property, never in a JS request bag.
    property var preview: null
    signal started()
    signal cancelPendingSelection()
    signal sourceReady(string text)
    signal extracted()

    function cancel() {
        activeRequest = null
        cancelPendingSelection()
        flush.stop()
        watchdog.stop()
        translation.abort()
        vision.abort()
        ocrEngine.cancel()
    }

    function stop() {
        if (activeRequest && activeRequest.service) output = activeRequest.service.responseData
        cancel()
        phase = TranslationSession.Stopped
    }

    function reset(nextTask) {
        cancel()
        task = nextTask
        preview = null
        output = ""
        rawError = ""
        cacheHitKey = ""
        phase = TranslationSession.Ready
    }

    function fail(message) {
        cancel()
        rawError = message
        phase = TranslationSession.Failed
    }

    function restore(entry) {
        reset(TranslationSession.Text)
        sourceReady(entry.source || "")
        output = entry.result
        started()
    }

    function translate(text, language) {
        if (!text.trim()) return
        const key = language + "\n" + text.trim()
        const bypass = cacheHitKey === key
        reset(TranslationSession.Text)
        submitText(text, language, bypass)
        started()
    }

    function submitText(text, language, bypass) {
        const cached = bypass ? "" : translationHistory.findCachedResult(text, language)
        if (cached) {
            activeRequest = null
            output = cached
            cacheHitKey = language + "\n" + text.trim()
            phase = TranslationSession.Cached
            return
        }
        // Never consult live input/target controls when a response arrives.
        activeRequest = Object.freeze({ service: translation, source: text, language: language })
        phase = TranslationSession.Translating
        translation.translate(text, language, setting.provider, setting.apiServer, setting.apiKey, setting.model)
    }

    function screenshot(image, language) {
        reset(TranslationSession.Screenshot)
        const route = setting.resolveScreenshotRoute(ocrEngine.available)
        if (route === "ocr") {
            recognize(image, language)
        } else {
            preview = image
            const request = Object.freeze({ service: vision, source: "", language: language,
                provider: setting.provider, apiServer: setting.apiServer,
                model: setting.effectiveScreenshotVisionModel(), allowFallback: route === "vision-or-ocr" })
            activeRequest = request
            phase = TranslationSession.Translating
            vision.translateImage(image, language, request.provider, request.apiServer, setting.apiKey,
                                  request.model, setting.screenshotMaxImageWidth, setting.screenshotJpegQuality)
        }
        started()
    }

    function extract(image) {
        reset(TranslationSession.Extract)
        recognize(image, "")
        started()
    }

    function recognize(image, language) {
        preview = null
        if (!ocrEngine.available) {
            fail(ocrEngine.unavailableReason || "OCR is not available on this platform")
            return
        }
        activeRequest = Object.freeze({ service: null, language: language })
        phase = TranslationSession.Recognizing
        watchdog.restart()
        ocrEngine.recognize(image)
    }

    TranslationService { id: translation }
    VisionTranslationService { id: vision }

    Timer {
        id: flush
        interval: 50
        onTriggered: if (stream.target) session.output = stream.target.responseData
    }
    Timer {
        id: watchdog
        interval: 20000
        onTriggered: session.fail("OCR timed out: no text was recognized")
    }

    Connections {
        id: stream
        target: session.activeRequest ? session.activeRequest.service : null
        function onResponseDataChanged() { if (!flush.running) flush.start() }
        function onTranslationFinished(text) {
            const request = session.activeRequest
            flush.stop()
            session.activeRequest = null
            session.output = text
            session.phase = TranslationSession.Ready
            if (request.service === vision)
                setting.recordVisionCapability(request.provider, request.apiServer, request.model, true)
            translationHistory.addEntry(session.task === TranslationSession.Text ? "text" : "screenshot",
                                        request.source, text, request.language)
        }
        function onTranslationFailed(error) {
            const request = session.activeRequest
            if (request.service === vision && vision.lastFailureVisionUnsupported) {
                setting.recordVisionCapability(request.provider, request.apiServer, request.model, false)
                if (request.allowFallback && ocrEngine.available && session.preview !== null) {
                    flush.stop()
                    session.recognize(session.preview, request.language)
                    return
                }
            }
            session.fail(error)
        }
        function onTranslationIncomplete(partial, reason) {
            const request = session.activeRequest
            flush.stop()
            session.activeRequest = null
            session.output = partial
            session.rawError = reason
            session.phase = TranslationSession.Incomplete
            if (request.service === vision && partial.length > 0)
                setting.recordVisionCapability(request.provider, request.apiServer, request.model, true)
        }
    }

    Connections {
        target: ocrEngine
        function onRecognized(text) {
            if (session.phase !== TranslationSession.Recognizing || !session.activeRequest) return
            watchdog.stop()
            const trimmed = text.trim()
            if (!trimmed) {
                session.fail("No text recognized in the screenshot")
                return
            }
            const language = session.activeRequest.language
            session.activeRequest = null
            session.sourceReady(trimmed)
            if (session.task === TranslationSession.Extract) {
                session.phase = TranslationSession.Ready
                session.extracted()
                return
            }
            session.submitText(trimmed, language, false)
        }
        function onRecognitionFailed(message) {
            if (session.phase === TranslationSession.Recognizing && session.activeRequest) session.fail(message)
        }
    }
}
