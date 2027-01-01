# Unit tests. Added only when Qt6::Test is available; the parent
# CMakeLists.txt guards on the same condition.
add_executable(tst_streamparser
    tst_streamparser.cpp
    ${CMAKE_SOURCE_DIR}/src/translation/StreamParser.cpp
)
target_include_directories(tst_streamparser PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_streamparser PRIVATE Qt6::Test)
add_test(NAME tst_streamparser COMMAND tst_streamparser)

add_executable(tst_thinkingpolicy
    tst_thinkingpolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/ThinkingPolicy.cpp
)
target_include_directories(tst_thinkingpolicy PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_thinkingpolicy PRIVATE Qt6::Test)
add_test(NAME tst_thinkingpolicy COMMAND tst_thinkingpolicy)

add_executable(tst_providerendpointbuilder
    tst_providerendpointbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/ProviderEndpointBuilder.cpp
)
target_include_directories(tst_providerendpointbuilder PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_providerendpointbuilder PRIVATE Qt6::Test)
add_test(NAME tst_providerendpointbuilder COMMAND tst_providerendpointbuilder)

# I18n.qml is exercised as a QML singleton; the test stages a module
# directory at runtime, so it only needs the source path to copy from.
add_executable(tst_i18n
    tst_i18n.cpp
)
target_compile_definitions(tst_i18n PRIVATE
    I18N_QML_SOURCE="${CMAKE_SOURCE_DIR}/qml/I18n.qml"
    I18N_QML_DIR="${CMAKE_SOURCE_DIR}/qml")
target_link_libraries(tst_i18n PRIVATE Qt6::Quick Qt6::Test)
add_test(NAME tst_i18n COMMAND tst_i18n)

# The screenshot shown in the input panel for vision-model sessions: URL
# uniqueness (QML caches by URL) and the size contract of the image provider.
add_executable(tst_screenshotpreview
    tst_screenshotpreview.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ScreenshotPreviewProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ScreenshotPreviewProvider.h
)
target_include_directories(tst_screenshotpreview PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_screenshotpreview PRIVATE Qt6::Quick Qt6::Test)
add_test(NAME tst_screenshotpreview COMMAND tst_screenshotpreview)

add_executable(tst_visionmodelcapability
    tst_visionmodelcapability.cpp
)
target_include_directories(tst_visionmodelcapability PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_visionmodelcapability PRIVATE Qt6::Test)
add_test(NAME tst_visionmodelcapability COMMAND tst_visionmodelcapability)

add_executable(tst_imagepayloadbuilder
    tst_imagepayloadbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/vision/ImagePayloadBuilder.cpp
)
target_include_directories(tst_imagepayloadbuilder PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_imagepayloadbuilder PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME tst_imagepayloadbuilder COMMAND tst_imagepayloadbuilder)

# Setting only pulls in header-only helpers (ProviderDefaults,
# VisionModelCapability), so Qt6::Test (Core) is enough.
add_executable(tst_setting
    tst_setting.cpp
    ${CMAKE_SOURCE_DIR}/src/settings/Setting.cpp
    ${CMAKE_SOURCE_DIR}/src/settings/SecretStoreNull.cpp
)
target_include_directories(tst_setting PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_setting PRIVATE Qt6::Test)
add_test(NAME tst_setting COMMAND tst_setting)

# End-to-end streaming test against a scripted in-process HTTP server; needs
# Network for QTcpServer/QTcpSocket and the full translation module chain.
set(chat_sources
    ${CMAKE_SOURCE_DIR}/src/translation/TranslationService.cpp
    ${CMAKE_SOURCE_DIR}/src/translation/StreamingChatClient.cpp
    ${CMAKE_SOURCE_DIR}/src/translation/PromptBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/translation/StreamParser.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/NetworkErrorMapper.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/ProviderEndpointBuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/SharedNetworkAccessManager.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/ThinkingPolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/vision/VisionTranslationService.cpp
    ${CMAKE_SOURCE_DIR}/src/vision/ImagePayloadBuilder.cpp
)
add_executable(tst_streamingchatclient tst_streamingchatclient.cpp ${chat_sources})
target_include_directories(tst_streamingchatclient PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_streamingchatclient PRIVATE Qt6::Gui Qt6::Network Qt6::Concurrent Qt6::Test)
add_test(NAME tst_streamingchatclient COMMAND tst_streamingchatclient)

# Exercise actual AppView / Settings controls against loopback endpoints.
add_executable(tst_appflows tst_appflows.cpp ${chat_sources}
    ${CMAKE_SOURCE_DIR}/TransAI.qrc
    ${CMAKE_SOURCE_DIR}/src/app/AutoStartManager.cpp
    ${CMAKE_SOURCE_DIR}/src/app/WindowDismissHelper.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ScreenshotPreviewProvider.cpp
    ${CMAKE_SOURCE_DIR}/src/app/TranslationHistory.cpp
    ${CMAKE_SOURCE_DIR}/src/ocr/OcrEngine.h
    ${CMAKE_SOURCE_DIR}/src/ocr/OcrEngineNull.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/ModelDiscoveryService.cpp
    ${CMAKE_SOURCE_DIR}/src/settings/Setting.cpp
    ${CMAKE_SOURCE_DIR}/src/settings/SecretStoreNull.cpp
    ${CMAKE_SOURCE_DIR}/src/update/UpdateLogic.cpp
    ${CMAKE_SOURCE_DIR}/src/update/UpdateService.cpp)
target_include_directories(tst_appflows PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_appflows PRIVATE Qt6::Quick Qt6::Network Qt6::Concurrent Qt6::Test)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_link_libraries(tst_appflows PRIVATE advapi32)
endif()
add_test(NAME tst_appflows COMMAND tst_appflows)
set_tests_properties(tst_appflows PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")

add_executable(tst_translationhistory
    tst_translationhistory.cpp
    ${CMAKE_SOURCE_DIR}/src/app/TranslationHistory.cpp
)
target_include_directories(tst_translationhistory PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_translationhistory PRIVATE Qt6::Test)
add_test(NAME tst_translationhistory COMMAND tst_translationhistory)

# OCR language-selection helpers live in the (platform-neutral) tesseract
# fallback backend source; the test does not need a tesseract binary.
add_executable(tst_ocrengine
    tst_ocrengine.cpp
    ${CMAKE_SOURCE_DIR}/src/ocr/OcrEngine.h
    ${CMAKE_SOURCE_DIR}/src/ocr/TesseractOcrEngine.cpp
)
target_include_directories(tst_ocrengine PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_ocrengine PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME tst_ocrengine COMMAND tst_ocrengine)

# Pure post-processing of the bundled OCR backend (score map -> boxes, reading
# order, CTC decoding, model discovery). No ncnn, no model files.
add_executable(tst_ocrpostprocess
    tst_ocrpostprocess.cpp
    ${CMAKE_SOURCE_DIR}/src/ocr/OcrPostProcess.cpp
    ${CMAKE_SOURCE_DIR}/src/ocr/OcrModelLocator.cpp
)
target_include_directories(tst_ocrpostprocess PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_ocrpostprocess PRIVATE Qt6::Test)
add_test(NAME tst_ocrpostprocess COMMAND tst_ocrpostprocess)

# End-to-end recognition with the bundled models. Only built when the bundled
# backend is active; the test skips itself when the model files are absent, so
# a fresh checkout without scripts/fetch_ocr_models.sh still passes.
if(TRANSAI_OCR_BACKEND_ACTIVE STREQUAL "ncnn")
    add_executable(tst_rapidocr
        tst_rapidocr.cpp
        ${CMAKE_SOURCE_DIR}/src/ocr/OcrEngine.h
        ${CMAKE_SOURCE_DIR}/src/ocr/RapidOcrEngine.cpp
        ${CMAKE_SOURCE_DIR}/src/ocr/OcrPostProcess.cpp
        ${CMAKE_SOURCE_DIR}/src/ocr/OcrModelLocator.cpp
    )
    target_include_directories(tst_rapidocr PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_compile_definitions(tst_rapidocr PRIVATE
        TRANSAI_OCR_SOURCE_MODEL_DIR="${TRANSAI_OCR_MODEL_DIR}"
        TRANSAI_OCR_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    target_link_libraries(tst_rapidocr PRIVATE Qt6::Gui Qt6::Quick Qt6::Test Qt6::Concurrent ncnn)
    add_test(NAME tst_rapidocr COMMAND tst_rapidocr)
endif()

add_executable(tst_networkerrormapper
    tst_networkerrormapper.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/NetworkErrorMapper.cpp
)
target_include_directories(tst_networkerrormapper PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_networkerrormapper PRIVATE Qt6::Network Qt6::Test)
add_test(NAME tst_networkerrormapper COMMAND tst_networkerrormapper)

# Pure geometry: the preview-pixel → original-image mapping used by the
# in-app region selection overlay (header-only helper).
add_executable(tst_screenshotgeometry
    tst_screenshotgeometry.cpp
)
target_include_directories(tst_screenshotgeometry PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_screenshotgeometry PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME tst_screenshotgeometry COMMAND tst_screenshotgeometry)

add_executable(tst_screenshotcapture tst_screenshotcapture.cpp
    ${CMAKE_SOURCE_DIR}/src/capture/ScreenshotCaptureService.cpp
    ${CMAKE_SOURCE_DIR}/src/capture/PortalScreenshotBackend.cpp)
target_include_directories(tst_screenshotcapture PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_screenshotcapture PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME tst_screenshotcapture COMMAND tst_screenshotcapture)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(tst_screenshotcapture PRIVATE Qt6::DBus)
    add_executable(tst_portalscreenshot tst_portalscreenshot.cpp
        ${CMAKE_SOURCE_DIR}/src/capture/PortalScreenshotBackend.cpp)
    target_include_directories(tst_portalscreenshot PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(tst_portalscreenshot PRIVATE Qt6::Gui Qt6::DBus Qt6::Test)
    add_test(NAME tst_portalscreenshot COMMAND tst_portalscreenshot)

    add_executable(tst_selectiontextprovider tst_selectiontextprovider.cpp
        ${CMAKE_SOURCE_DIR}/src/input/SelectionTextProvider.cpp)
    target_include_directories(tst_selectiontextprovider PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(tst_selectiontextprovider PRIVATE Qt6::Gui Qt6::Test)
    add_test(NAME tst_selectiontextprovider COMMAND tst_selectiontextprovider)
endif()

# Force only the desktop lookup route; the test supplies the blocking lookup
# instead of linking UI Automation or AX, and never opens a display.
find_package(Qt6 QUIET COMPONENTS Concurrent)
if(TARGET Qt6::Concurrent)
    add_executable(tst_nativeselectionqueue tst_nativeselectionqueue.cpp
        ${CMAKE_SOURCE_DIR}/src/input/SelectionTextProvider.cpp)
    target_include_directories(tst_nativeselectionqueue PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_compile_definitions(tst_nativeselectionqueue PRIVATE TRANSAI_TEST_NATIVE_SELECTION)
    target_link_libraries(tst_nativeselectionqueue PRIVATE Qt6::Concurrent Qt6::Gui Qt6::Test)
    add_test(NAME tst_nativeselectionqueue COMMAND tst_nativeselectionqueue)
endif()

# Window-dismiss policy needs a QGuiApplication (offscreen) for QWindow.
add_executable(tst_windowdismiss
    tst_windowdismiss.cpp
    ${CMAKE_SOURCE_DIR}/src/app/WindowDismissHelper.cpp
)
target_include_directories(tst_windowdismiss PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_windowdismiss PRIVATE Qt6::Gui Qt6::Test)
foreach(target tst_windowdismiss tst_appflows)
    if(WIN32)
        target_link_libraries(${target} PRIVATE dwmapi)
    elseif(APPLE)
        target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/src/app/WindowMaterialMac.mm)
        target_link_libraries(${target} PRIVATE ${APPKIT_LIBRARY})
    elseif(TARGET X11::X11)
        target_link_libraries(${target} PRIVATE X11::X11)
    endif()
endforeach()
add_test(NAME tst_windowdismiss COMMAND tst_windowdismiss)

# Single-instance command socket: forwarding + stale-socket recovery.
add_executable(tst_applicationcommandserver
    tst_applicationcommandserver.cpp
    ${CMAKE_SOURCE_DIR}/src/app/ApplicationCommandServer.cpp
)
target_include_directories(tst_applicationcommandserver PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_applicationcommandserver PRIVATE Qt6::Network Qt6::Test)
add_test(NAME tst_applicationcommandserver COMMAND tst_applicationcommandserver)

# Windows copy-fallback safety policy (header-only): terminal blocklist,
# clipboard format allowlist, and synthetic Ctrl+C keystroke ordering.
add_executable(tst_windowsselectionfallback
    tst_windowsselectionfallback.cpp
)
target_include_directories(tst_windowsselectionfallback PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_windowsselectionfallback PRIVATE Qt6::Test)
add_test(NAME tst_windowsselectionfallback COMMAND tst_windowsselectionfallback)

# Hotkey uniqueness arbitration (header-only): one chord = one action.
add_executable(tst_shortcutconflict
    tst_shortcutconflict.cpp
)
target_include_directories(tst_shortcutconflict PRIVATE ${CMAKE_SOURCE_DIR}/src)
# Qt6::Gui is needed for ShortcutConflict.h's QKeySequence, but the suite itself
# creates no GUI: QTEST_GUILESS_MAIN keeps it off the platform-plugin path so it
# also runs on headless CI runners.
target_link_libraries(tst_shortcutconflict PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME tst_shortcutconflict COMMAND tst_shortcutconflict)

# Launch-at-login formatting & file helpers.
add_executable(tst_autostart
    tst_autostart.cpp
    ${CMAKE_SOURCE_DIR}/src/app/AutoStartManager.cpp
)
target_include_directories(tst_autostart PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_autostart PRIVATE Qt6::Test)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_link_libraries(tst_autostart PRIVATE advapi32)
endif()
add_test(NAME tst_autostart COMMAND tst_autostart)

# Auto-update logic (SemVer, manifest/SHA256SUMS parsing, China mirror failover,
# package header + SHA-256 verification) + loopback UpdateService E2E flow.
add_executable(tst_update
    tst_update.cpp
    ${CMAKE_SOURCE_DIR}/src/update/UpdateLogic.cpp
    ${CMAKE_SOURCE_DIR}/src/update/UpdateService.cpp
    ${CMAKE_SOURCE_DIR}/src/settings/Setting.cpp
    ${CMAKE_SOURCE_DIR}/src/settings/SecretStoreNull.cpp
)
target_include_directories(tst_update PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_update PRIVATE Qt6::Gui Qt6::Network Qt6::Concurrent Qt6::Test)
add_test(NAME tst_update COMMAND tst_update)
set_tests_properties(tst_update PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
