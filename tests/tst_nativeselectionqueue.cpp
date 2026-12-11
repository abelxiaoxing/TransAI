#include "input/FocusedSelection.h"
#include "input/SelectionTextProvider.h"

#include <QCoreApplication>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QThreadPool>
#include <QtTest>

#include <atomic>

namespace {
struct Script {
    QSemaphore entered;
    QSemaphore resume;
    std::atomic_int reads{0};
    FocusedSelection next;
};
Script* script = nullptr;
} // namespace

// Link-time substitute for UIA/AX. Only the first lookup blocks, so a broken
// implementation submitting extra work can't deadlock the test on teardown.
FocusedSelection readFocusedSelection()
{
    if (++script->reads == 1) {
        script->entered.release();
        script->resume.acquire();
        return {QStringLiteral("obsolete selection"), {}};
    }
    return script->next;
}

class NativeSelectionQueueTest : public QObject {
    Q_OBJECT
private slots:
    void overlappingRequests_data()
    {
        QTest::addColumn<bool>("cancel");
        QTest::addColumn<bool>("requestAfterCancel");
        QTest::addColumn<bool>("awaitTimeout");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("error");
        QTest::addColumn<QString>("expectedFailure");
        const QString fresh = QStringLiteral("  fresh selection\n");
        const QString error = QStringLiteral("selection access denied");
        QTest::newRow("latest wins") << false << false << false << fresh << QString() << QString();
        QTest::newRow("cancel discards pending") << true << false << false << fresh << QString() << QString();
        QTest::newRow("explicit request after cancel") << true << true << false << fresh << QString() << QString();
        QTest::newRow("blank selection") << false << false << false << QStringLiteral(" \n") << QString()
                                         << QStringLiteral("No selected text found");
        QTest::newRow("native failure") << false << false << false << QString() << error << error;
        QTest::newRow("timeout discards pending; next request recovers") << false << false << true << fresh
            << QString() << QStringLiteral("The focused application did not respond. Try screenshot translation instead.");
    }

    void overlappingRequests()
    {
        QFETCH(bool, cancel);
        QFETCH(bool, requestAfterCancel);
        QFETCH(bool, awaitTimeout);
        QFETCH(QString, text);
        QFETCH(QString, error);
        QFETCH(QString, expectedFailure);
        Script fixture;
        script = &fixture;
        auto* pool = QThreadPool::globalInstance();
        const auto cleanup = qScopeGuard([&] {
            fixture.resume.release(); // also unblock on early assertion failure
            pool->waitForDone();
            script = nullptr;
        });
        SelectionTextProvider provider;
        QSignalSpy ready(&provider, &SelectionTextProvider::selectedTextReady);
        QSignalSpy failed(&provider, &SelectionTextProvider::selectedTextFailed);

        provider.requestSelectedText();
        QVERIFY(fixture.entered.tryAcquire(1, 5000));
        for (int i = 0; i < 4; ++i)
            provider.requestSelectedText();
        if (cancel)
            provider.cancelRequest();
        if (requestAfterCancel)
            provider.requestSelectedText();
        if (awaitTimeout) {
            QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 6000);
            QCOMPARE(failed.first().first().toString(), expectedFailure);
        }

        // Drain already-submitted work without dispatching the watcher's
        // finished event. Even on a single-thread pool, extra jobs show up here.
        fixture.resume.release();
        QVERIFY(pool->waitForDone(5000));
        QCOMPARE(fixture.reads.load(), 1);
        fixture.next = {text, error}; // selection available only to a fresh read
        QCoreApplication::sendPostedEvents();
        QVERIFY(pool->waitForDone(5000));
        QCoreApplication::sendPostedEvents();

        if (awaitTimeout) {
            QCOMPARE(fixture.reads.load(), 1);
            QCOMPARE(ready.count(), 0);
            QCOMPARE(failed.count(), 1);
            provider.requestSelectedText();
            QTRY_COMPARE(ready.count(), 1);
            QCOMPARE(ready.first().first().toString(), text);
        } else if (cancel && !requestAfterCancel) {
            QCOMPARE(fixture.reads.load(), 1);
            QCOMPARE(ready.count() + failed.count(), 0);
        } else {
            QCOMPARE(fixture.reads.load(), 2);
            if (expectedFailure.isEmpty()) {
                QCOMPARE(failed.count(), 0);
                QCOMPARE(ready.count(), 1);
                QCOMPARE(ready.first().first().toString(), text);
            } else {
                QCOMPARE(ready.count(), 0);
                QCOMPARE(failed.count(), 1);
                QCOMPARE(failed.first().first().toString(), expectedFailure);
            }
        }
    }
};

QTEST_GUILESS_MAIN(NativeSelectionQueueTest)
#include "tst_nativeselectionqueue.moc"
