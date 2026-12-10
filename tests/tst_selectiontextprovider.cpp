#include "input/SelectionTextProvider.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QProcess>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

#include <cstdio>

namespace {
const QString before = QStringLiteral("regular clipboard before the request");
const QString unrelated = QStringLiteral("an unrelated new clipboard entry");
const QString selection = QStringLiteral("  外部の選択\nsecond line  ");
const QString privateFormat = QStringLiteral("application/x-transai-clipboard-test");
const QByteArray beforeBinary("old data");
const QByteArray binary("\xff\0data", 6);

// A different process owns PRIMARY. Only when the real X server requests its
// text does this app also publish an unrelated CLIPBOARD entry (including a
// non-text format). Nothing here uses or even connects to the user's display.
class PrimaryOwnerData : public QMimeData {
protected:
    QVariant retrieveData(const QString& format, QMetaType type) const override
    {
        if (!m_published && format.startsWith(QStringLiteral("text/plain"))) {
            m_published = true;
            auto* update = new QMimeData;
            update->setText(unrelated);
            update->setData(privateFormat, binary);
            QGuiApplication::clipboard()->setMimeData(update, QClipboard::Clipboard);
        }
        return QMimeData::retrieveData(format, type);
    }
private:
    mutable bool m_published = false;
};

int runOwner(const QString& mode)
{
    auto* clipboard = QGuiApplication::clipboard();
    // Keep the same advertised TARGETS while changing both payloads: XCB
    // caches the format list until its next selection-notify event.
    auto* original = new QMimeData;
    original->setText(before);
    original->setData(privateFormat, beforeBinary);
    clipboard->setMimeData(original, QClipboard::Clipboard);
    if (mode != "none") {
        auto* primary = new PrimaryOwnerData;
        primary->setText(mode == "selected" ? selection : QStringLiteral("   "));
        clipboard->setMimeData(primary, QClipboard::Selection);
    }
    QGuiApplication::sync();
    std::puts("ready");
    std::fflush(stdout);
    return QGuiApplication::exec();
}
} // namespace

class NativeSelectionTest : public QObject {
    Q_OBJECT
private slots:
    void externalPrimary_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("real external selection") << QStringLiteral("selected");
        QTest::newRow("blank selection and racing clipboard update") << QStringLiteral("blank");
        QTest::newRow("no primary owner but nonempty clipboard") << QStringLiteral("none");
    }

    void externalPrimary()
    {
        QFETCH(QString, mode);
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("xcb"));
        QProcess owner;
        owner.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        owner.start(QCoreApplication::applicationFilePath(), {"--own-primary", mode});
        const auto cleanup = qScopeGuard([&] { owner.kill(); owner.waitForFinished(3000); });
        QVERIFY(owner.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(owner.canReadLine(), 5000);
        QCOMPARE(owner.readLine().trimmed(), QByteArray("ready"));
        auto* clipboard = QGuiApplication::clipboard();
        QCOMPARE(clipboard->text(QClipboard::Clipboard), before);

        SelectionTextProvider provider;
        QSignalSpy ready(&provider, &SelectionTextProvider::selectedTextReady);
        QSignalSpy failed(&provider, &SelectionTextProvider::selectedTextFailed);
        provider.requestSelectedText();
        QTRY_COMPARE(ready.count() + failed.count(), 1);
        if (mode == "selected") {
            QCOMPARE(ready.count(), 1);
            QCOMPARE(ready.first().first().toString(), selection);
        } else {
            QCOMPARE(failed.count(), 1);
            QVERIFY(!failed.first().first().toString().isEmpty());
        }
        if (mode == "none") {
            QCOMPARE(clipboard->text(QClipboard::Clipboard), before);
            QCOMPARE(clipboard->mimeData(QClipboard::Clipboard)->data(privateFormat), beforeBinary);
        } else {
            QCOMPARE(clipboard->text(QClipboard::Clipboard), unrelated);
            QCOMPARE(clipboard->mimeData(QClipboard::Clipboard)->data(privateFormat), binary);
        }
    }
};

class TestSelectionTextProvider : public QObject {
    Q_OBJECT
private slots:
    void unavailableSelectionNeverTouchesClipboard()
    {
        auto* clipboard = QGuiApplication::clipboard();
        clipboard->setText(unrelated);
        QSignalSpy changes(clipboard, &QClipboard::dataChanged);
        SelectionTextProvider provider;
        QSignalSpy ready(&provider, &SelectionTextProvider::selectedTextReady);
        QSignalSpy failed(&provider, &SelectionTextProvider::selectedTextFailed);
        provider.requestSelectedText();
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!failed.first().first().toString().isEmpty());
        QCOMPARE(ready.count(), 0);
        QCOMPARE(changes.count(), 0); // not even a temporary marker
        QCOMPARE(clipboard->text(), unrelated);
    }

    void isolatedX11()
    {
        const QString runner = QStandardPaths::findExecutable("xvfb-run");
        if (runner.isEmpty() || QStandardPaths::findExecutable("Xvfb").isEmpty()) {
            QSKIP("Install Xvfb and xvfb-run for the real, isolated X11 selection tests");
        }
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("TRANSAI_TEST_PRIVATE_X11", "1");
        child.setProcessEnvironment(env);
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.start(runner, {"-a", QCoreApplication::applicationFilePath(), "--under-xvfb"});
        QVERIFY(child.waitForFinished(30000));
        const QByteArray log = child.readAll();
        QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, log.constData());
    }
};

int main(int argc, char** argv)
{
    // Native fixtures only run as children of xvfb-run. A direct test run,
    // including one from a graphical login, always starts offscreen.
    const QByteArray action = argc > 1 ? argv[1] : "";
    if (qEnvironmentVariableIsSet("TRANSAI_TEST_PRIVATE_X11")
        && (action == "--under-xvfb" || action == "--own-primary")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
        QGuiApplication app(argc, argv);
        if (action == "--own-primary") {
            return runOwner(app.arguments().at(2));
        }
        NativeSelectionTest test;
        return QTest::qExec(&test, 1, argv);
    }
    qunsetenv("DISPLAY");
    qunsetenv("WAYLAND_DISPLAY");
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestSelectionTextProvider test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_selectiontextprovider.moc"
