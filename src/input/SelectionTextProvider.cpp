#include "input/SelectionTextProvider.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

#ifdef TRANSAI_HAS_NATIVE_SELECTION
#include "input/FocusedSelection.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#endif

namespace {
QString waylandFailureReason(const QString& detail)
{
    QString reason = QStringLiteral("No selected text is available. Select text in another application, then trigger translation again.");
    if (!detail.isEmpty()) {
        reason += QStringLiteral(" (%1)").arg(detail);
    }
    return reason;
}
} // namespace

SelectionTextProvider::SelectionTextProvider(QObject* parent)
    : QObject(parent)
{
#ifdef TRANSAI_HAS_NATIVE_SELECTION
    m_nativeDeadline.setSingleShot(true);
    m_nativeDeadline.setInterval(3000);
    connect(&m_nativeDeadline, &QTimer::timeout, this, [this] {
        // The native call may still be blocked. Invalidate it and drop the
        // queued read without releasing its worker slot or translating later.
        cancelRequest();
        emit selectedTextFailed(QStringLiteral("The focused application did not respond. Try screenshot translation instead."));
    });
#endif
}

void SelectionTextProvider::requestSelectedText()
{
    cancelRequest();
#ifdef TRANSAI_TEST_NATIVE_SELECTION
    // The guiless test links its own readFocusedSelection(), not a native backend.
    const QString platform = QStringLiteral("windows");
#else
    const QString platform = QGuiApplication::platformName();
#endif
    if (platform.contains("wayland", Qt::CaseInsensitive)) {
        requestWaylandSelectedText();
        return;
    }
    if (platform == "xcb") {
        readPrimarySelection({}, false);
        return;
    }
#ifdef TRANSAI_HAS_NATIVE_SELECTION
    if (platform == "windows" || platform == "cocoa") {
        m_nativeDeadline.start(); // includes time spent waiting behind an earlier lookup
        requestNativeSelectedText();
        return;
    }
#endif
    emit selectedTextFailed(QStringLiteral("This platform does not expose selected text"));
}

#ifdef TRANSAI_HAS_NATIVE_SELECTION
void SelectionTextProvider::requestNativeSelectedText()
{
    if (m_nativeLookupInFlight) {
        m_nativeLookupPending = true;
        return;
    }

    // UIA and AX can block on the focused app. Keep the slot occupied until
    // completion, even if cancelRequest() invalidates its result meanwhile.
    m_nativeLookupInFlight = true;
    auto* watcher = new QFutureWatcher<FocusedSelection>(this);
    connect(watcher, &QFutureWatcher<FocusedSelection>::finished, this,
            [this, watcher, request = m_request] {
        watcher->deleteLater();
        m_nativeLookupInFlight = false;
        if (m_nativeLookupPending) {
            m_nativeLookupPending = false;
            requestNativeSelectedText(); // fresh read for the latest request
        } else if (request == m_request) {
            m_nativeDeadline.stop();
            const auto selection = watcher->result();
            finishRequest(request, selection.text, selection.error);
        }
    });
    watcher->setFuture(QtConcurrent::run(readFocusedSelection));
}
#endif

void SelectionTextProvider::cancelRequest()
{
    ++m_request;
#ifdef TRANSAI_HAS_NATIVE_SELECTION
    m_nativeDeadline.stop();
    m_nativeLookupPending = false;
#endif
    if (m_waylandSelectionProcess) {
        disconnect(m_waylandSelectionProcess, nullptr, this, nullptr);
        m_waylandSelectionProcess->kill();
        m_waylandSelectionProcess->deleteLater();
        m_waylandSelectionProcess = nullptr;
    }
}

void SelectionTextProvider::requestWaylandSelectedText()
{
    const QString wlPaste = QStandardPaths::findExecutable("wl-paste");
    if (wlPaste.isEmpty()) {
        readPrimarySelection(waylandFailureReason(QStringLiteral("wl-paste is not installed")), true);
        return;
    }

    QProcess* process = new QProcess(this);
    m_waylandSelectionProcess = process;
    process->setProgram(wlPaste);
    process->setArguments({"--primary", "--no-newline"});

    connect(process, &QProcess::finished, this,
        [this, process](int exitCode, QProcess::ExitStatus exitStatus) {
            if (m_waylandSelectionProcess != process) {
                return;
            }
            m_waylandSelectionProcess = nullptr;

            const QString selectedText = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
            const QString errorDetail = QString::fromUtf8(process->readAllStandardError()).trimmed();
            process->deleteLater();

            if (exitStatus == QProcess::NormalExit && exitCode == 0 && !selectedText.isEmpty()) {
                emit selectedTextReady(selectedText);
                return;
            }
            emit selectedTextFailed(waylandFailureReason(errorDetail));
        });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || m_waylandSelectionProcess != process) {
            return;
        }
        m_waylandSelectionProcess = nullptr;
        const QString detail = process->errorString();
        process->deleteLater();
        readPrimarySelection(waylandFailureReason(detail), true);
    });

    process->start();
    QTimer::singleShot(1200, process, [this, process]() {
        if (m_waylandSelectionProcess != process) {
            return;
        }
        m_waylandSelectionProcess = nullptr;
        disconnect(process, nullptr, this, nullptr);
        process->kill();
        process->deleteLater();
        emit selectedTextFailed(waylandFailureReason(QStringLiteral("primary selection request timed out")));
    });
}

void SelectionTextProvider::readPrimarySelection(const QString& unavailableReason, bool trim)
{
    const quint64 request = m_request;
    const QClipboard* clipboard = QGuiApplication::clipboard();
    // Selection is X11 PRIMARY (or its Wayland equivalent), never CLIPBOARD.
    QString text;
    if (clipboard && clipboard->supportsSelection()) {
        text = clipboard->text(QClipboard::Selection);
    }
    finishRequest(request, trim ? text.trimmed() : text, unavailableReason);
}

void SelectionTextProvider::finishRequest(quint64 request, const QString& text, const QString& unavailableReason)
{
    if (request != m_request) {
        return;
    }
    if (QStringView(text).trimmed().isEmpty()) {
        emit selectedTextFailed(unavailableReason.isEmpty() ? QStringLiteral("No selected text found") : unavailableReason);
    } else {
        emit selectedTextReady(text);
    }
}
