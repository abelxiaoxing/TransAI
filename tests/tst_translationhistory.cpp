#include <QtTest>

#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <QStandardPaths>
#include "app/TranslationHistory.h"

// Round-trip and capacity tests for TranslationHistory, isolated through
// QStandardPaths test mode so the real user config directory is untouched.
class TestTranslationHistory : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void addAndReload();
    void blankResultsIgnored();
    void capacityCapped();
    void clearEmpties();
    void removeAtDeletesSingleEntry();
    void failedClearKeepsEntries();
    void screenshotEntriesHaveEmptySource();
    void findCachedResultMatchesIdenticalRequest();
};

void TestTranslationHistory::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
}

void TestTranslationHistory::addAndReload()
{
    {
        TranslationHistory history;
        QVERIFY(history.available());
        history.addEntry(QStringLiteral("text"), QStringLiteral("hello"),
                         QStringLiteral("你好"), QStringLiteral("简体中文"));
        QCOMPARE(history.entries().size(), 1);
        QCOMPARE(history.entries().first().toMap().value(QStringLiteral("source")).toString(),
                 QStringLiteral("hello"));
    }
    {
        // A fresh instance reads the persisted file back.
        TranslationHistory reloaded;
        QCOMPARE(reloaded.entries().size(), 1);
        const QVariantMap entry = reloaded.entries().first().toMap();
        QCOMPARE(entry.value(QStringLiteral("source")).toString(), QStringLiteral("hello"));
        QCOMPARE(entry.value(QStringLiteral("result")).toString(), QStringLiteral("你好"));
        QCOMPARE(entry.value(QStringLiteral("type")).toString(), QStringLiteral("text"));
        QVERIFY(!entry.value(QStringLiteral("timestamp")).toString().isEmpty());
    }
}

void TestTranslationHistory::blankResultsIgnored()
{
    TranslationHistory history;
    history.clear();
    history.addEntry(QStringLiteral("text"), QStringLiteral("hello"), QStringLiteral("  "), QString());
    QCOMPARE(history.entries().size(), 0);
}

void TestTranslationHistory::capacityCapped()
{
    TranslationHistory history;
    history.clear();
    for (int i = 0; i < TranslationHistory::maxEntries() + 5; ++i) {
        history.addEntry(QStringLiteral("text"), QStringLiteral("src%1").arg(i),
                         QStringLiteral("res%1").arg(i), QString());
    }
    QCOMPARE(history.entries().size(), TranslationHistory::maxEntries());
    // Newest first: the oldest 5 entries were dropped.
    QCOMPARE(history.entries().first().toMap().value(QStringLiteral("source")).toString(),
             QStringLiteral("src%1").arg(TranslationHistory::maxEntries() + 4));
    history.clear();
}

void TestTranslationHistory::clearEmpties()
{
    TranslationHistory history;
    history.addEntry(QStringLiteral("text"), QStringLiteral("a"), QStringLiteral("b"), QString());
    QVERIFY(history.clear());
    QCOMPARE(history.entries().size(), 0);

    TranslationHistory reloaded;
    QCOMPARE(reloaded.entries().size(), 0);
}

void TestTranslationHistory::removeAtDeletesSingleEntry()
{
    TranslationHistory history;
    history.clear();
    history.addEntry(QStringLiteral("text"), QStringLiteral("first"), QStringLiteral("1"), QStringLiteral("English"));
    history.addEntry(QStringLiteral("text"), QStringLiteral("second"), QStringLiteral("2"), QStringLiteral("English"));
    QCOMPARE(history.entries().size(), 2);
    QVERIFY(!history.removeAt(-1));
    QVERIFY(!history.removeAt(2));
    // Newest first: index 0 is "second", index 1 is "first".
    QVERIFY(history.removeAt(0));
    QCOMPARE(history.entries().size(), 1);
    QCOMPARE(history.entries().first().toMap().value(QStringLiteral("source")).toString(),
             QStringLiteral("first"));
    QCOMPARE(TranslationHistory().entries().size(), 1);
    history.clear();
}

void TestTranslationHistory::failedClearKeepsEntries()
{
    TranslationHistory history;
    QVERIFY(history.clear());
    history.addEntry("text", "private", "translation", "English");
    const QString path = QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
                             .filePath("translation-history.json");
    const QString kept = path + ".kept";
    QVERIFY(QFile::rename(path, kept));
    const auto restoreFile = qScopeGuard([&] {
        QDir().rmdir(path);
        if (QFile::exists(kept)) QFile::rename(kept, path);
        history.clear();
    });
    // An existing directory cannot be replaced by QSaveFile, even as root.
    QVERIFY(QDir().mkdir(path));
    QSignalSpy changed(&history, &TranslationHistory::entriesChanged);
    QVERIFY(!history.clear());
    QCOMPARE(changed.count(), 0);
    QCOMPARE(history.findCachedResult("private", "English"), QStringLiteral("translation"));
    QVERIFY(QDir().rmdir(path));
    QVERIFY(QFile::rename(kept, path));
    QCOMPARE(TranslationHistory().findCachedResult("private", "English"), QStringLiteral("translation"));
    QVERIFY(history.clear());
    QVERIFY(TranslationHistory().entries().isEmpty());
}

void TestTranslationHistory::screenshotEntriesHaveEmptySource()
{
    TranslationHistory history;
    history.clear();
    history.addEntry(QStringLiteral("screenshot"), QString(),
                     QStringLiteral("translated text"), QStringLiteral("English"));
    QCOMPARE(history.entries().size(), 1);
    const QVariantMap entry = history.entries().first().toMap();
    QCOMPARE(entry.value(QStringLiteral("type")).toString(), QStringLiteral("screenshot"));
    QCOMPARE(entry.value(QStringLiteral("source")).toString(), QString());
    history.clear();
}

void TestTranslationHistory::findCachedResultMatchesIdenticalRequest()
{
    TranslationHistory history;
    history.clear();
    history.addEntry(QStringLiteral("text"), QStringLiteral("hello"),
                     QStringLiteral("你好"), QStringLiteral("简体中文"));
    history.addEntry(QStringLiteral("screenshot"), QString(),
                     QStringLiteral("截图结果"), QStringLiteral("简体中文"));

    // Identical source + target language hits the stored result.
    QCOMPARE(history.findCachedResult(QStringLiteral("hello"), QStringLiteral("简体中文")),
             QStringLiteral("你好"));
    // Surrounding whitespace is not a different request.
    QCOMPARE(history.findCachedResult(QStringLiteral("  hello\n"), QStringLiteral("简体中文")),
             QStringLiteral("你好"));
    // Different target language, different text, empty source, screenshot
    // entries and blank lookups never match.
    QCOMPARE(history.findCachedResult(QStringLiteral("hello"), QStringLiteral("English")), QString());
    QCOMPARE(history.findCachedResult(QStringLiteral("hello!"), QStringLiteral("简体中文")), QString());
    QCOMPARE(history.findCachedResult(QString(), QStringLiteral("简体中文")), QString());
    QCOMPARE(history.findCachedResult(QStringLiteral("  "), QStringLiteral("简体中文")), QString());
    QCOMPARE(history.findCachedResult(QStringLiteral("截图结果"), QStringLiteral("简体中文")), QString());

    // A newer answer for the same request wins (the cache follows the history).
    history.addEntry(QStringLiteral("text"), QStringLiteral("hello"),
                     QStringLiteral("喂"), QStringLiteral("简体中文"),
                     QStringLiteral("ollama"), QStringLiteral("qwen2.5:7b"));
    QCOMPARE(history.findCachedResult(QStringLiteral("hello"), QStringLiteral("简体中文")),
             QStringLiteral("喂"));
    const QVariantMap cachedEntry = history.findCachedEntry(QStringLiteral("hello"), QStringLiteral("简体中文"));
    QCOMPARE(cachedEntry.value(QStringLiteral("provider")).toString(), QStringLiteral("ollama"));
    QCOMPARE(cachedEntry.value(QStringLiteral("model")).toString(), QStringLiteral("qwen2.5:7b"));

    // Metadata survives reload.
    TranslationHistory reloaded;
    const QVariantMap reloadedEntry = reloaded.findCachedEntry(QStringLiteral("hello"), QStringLiteral("简体中文"));
    QCOMPARE(reloadedEntry.value(QStringLiteral("provider")).toString(), QStringLiteral("ollama"));
    QCOMPARE(reloadedEntry.value(QStringLiteral("model")).toString(), QStringLiteral("qwen2.5:7b"));
    history.clear();
}

QTEST_GUILESS_MAIN(TestTranslationHistory)
#include "tst_translationhistory.moc"
