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
    property string cacheHitSource: ""
    property string lastActiveRoute: ""
    property var activeRequest: null
    // Vision-mode preview image (replaces the input panel while active).
    property var preview: null
    // Last captured screenshot retained across Vision, OCR and Extract modes
    // so users can proofread OCR against the original image or switch routes
    // without re-capturing.
    property var capturedImage: null
    signal started()
    signal cancelPendingSelection()
    signal sourceReady(string text)
    signal extracted()
    signal restored(var entry)

    function preconnect() {
        translation.preconnect(setting.provider, setting.apiServer)
    }

    // Character-ratio auto target language resolver shared by both text
    // translation and OCR fallback from a Vision "auto" screenshot request.
    function resolveAutoTextLanguage(text, autoToken) {
        if (autoToken !== "__auto_zh__" && autoToken !== "__auto_en__") {
            return autoToken
        }
        const uiPrimary = autoToken === "__auto_zh__" ? "简体中文" : "English"
        if (!text) return uiPrimary
        const kanaHangul = (text.match(/[\u3040-\u30ff\uac00-\ud7af]/g) || []).length
        const han = (text.match(/[\u3400-\u9fff\uf900-\ufaff]/g) || []).length
        const latin = (text.match(/[A-Za-z]/g) || []).length
        const total = kanaHangul + han + latin
        if (kanaHangul >= 2 || (total > 0 && kanaHangul / total >= 0.15)) {
            return uiPrimary
        }
        if (han > 0 && (latin === 0 || han / (han + latin) >= 0.30)) {
            return "English"
        }
        return "简体中文"
    }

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
        if (nextTask === TranslationSession.Text) {
            capturedImage = null
        }
        output = ""
        rawError = ""
        cacheHitKey = ""
        cacheHitSource = ""
        phase = TranslationSession.Ready
    }

    function fail(message) {
        cancel()
        rawError = message
        phase = TranslationSession.Failed
    }

    function restore(entry) {
        reset(TranslationSession.Text)
        const src = entry.source || ""
        const lang = entry.targetLanguage || ""
        sourceReady(src)
        output = entry.result
        if (src.trim().length > 0 && lang.length > 0) {
            cacheHitKey = lang + "\n" + src.trim()
            cacheHitSource = formatCacheOrigin(entry)
            phase = TranslationSession.Cached
        }
        restored(entry)
        started()
    }

    function formatCacheOrigin(entry) {
        if (!entry) return ""
        const model = (entry.model || "").trim()
        const provider = (entry.provider || "").trim()
        if (model.length > 0) return model
        return provider
    }

    function activeRouteKey() {
        return setting.provider + "\n" + setting.apiServer + "\n" + setting.model
    }

    function translate(text, language, forceBypass) {
        if (!text.trim()) return
        const resolvedLang = resolveAutoTextLanguage(text, language)
        const key = resolvedLang + "\n" + text.trim()
        const routeChanged = lastActiveRoute.length > 0 && lastActiveRoute !== activeRouteKey()
        const bypass = !!forceBypass || routeChanged || cacheHitKey === key
        reset(TranslationSession.Text)
        submitText(text, resolvedLang, bypass)
        started()
    }

    function submitText(text, language, bypass) {
        const resolvedLang = resolveAutoTextLanguage(text, language)
        const routeKey = activeRouteKey()
        const routeChanged = lastActiveRoute.length > 0 && lastActiveRoute !== routeKey
        lastActiveRoute = routeKey
        const skipCache = !!bypass || routeChanged
        const cachedEntry = skipCache ? null : translationHistory.findCachedEntry(text, resolvedLang)
        if (cachedEntry && cachedEntry.result) {
            activeRequest = null
            output = cachedEntry.result
            cacheHitKey = resolvedLang + "\n" + text.trim()
            cacheHitSource = formatCacheOrigin(cachedEntry)
            phase = TranslationSession.Cached
            return
        }
        // Never consult live input/target controls when a response arrives.
        activeRequest = Object.freeze({
            service: translation,
            source: text,
            language: resolvedLang,
            provider: setting.provider,
            model: setting.model
        })
        phase = TranslationSession.Translating
        translation.translate(text, resolvedLang, setting.provider, setting.apiServer, setting.apiKey, setting.model)
    }

    function screenshot(image, language) {
        reset(TranslationSession.Screenshot)
        capturedImage = image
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
        capturedImage = image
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
        interval: 25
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
        function onResponseDataChanged() {
            // Paint the very first token with zero artificial delay, then
            // coalesce subsequent chunks at ~40 Hz for smooth layout updates.
            if (session.output.length === 0) {
                flush.stop()
                if (stream.target) session.output = stream.target.responseData
                return
            }
            if (!flush.running) flush.start()
        }
        function onTranslationFinished(text) {
            const request = session.activeRequest
            flush.stop()
            session.activeRequest = null
            session.output = text
            session.phase = TranslationSession.Ready
            if (request.service === vision)
                setting.recordVisionCapability(request.provider, request.apiServer, request.model, true)
            const storedLang = (request.language === "__auto_zh__" || request.language === "__auto_en__")
                ? "" : request.language
            translationHistory.addEntry(session.task === TranslationSession.Text ? "text" : "screenshot",
                                        request.source, text, storedLang,
                                        request.provider || "", request.model || "")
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
