#include <QDeadlineTimer>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include <cstdio>

#include "app/ApplicationCommandServer.h"

namespace {
using Result = ApplicationCommandServer::StartupResult;

void report(const QByteArray& line)
{
    std::puts(line.constData());
    std::fflush(stdout);
}

// Use a real contender, but hold it at a stdin barrier so both processes can
// be ready before either attempts election. An owner stays up until it has
// reported the other launcher's command (or the crash test kills it).
int runCandidate(QCoreApplication& app, const QString& group, const QString& command)
{
    ApplicationCommandServer server;
    QObject::connect(&server, &ApplicationCommandServer::commandReceived, &app,
                     [&](const QString& message) {
                         report("received " + message.toUtf8());
                         app.quit();
                     });
    report("ready");
    if (std::getchar() != '\n') {
        return 1;
    }
    switch (server.startOrForward(command, group)) {
    case Result::Listening:
        report("owner");
        return app.exec();
    case Result::Forwarded:
        report("forwarded");
        return 0;
    case Result::Failed:
        report(server.errorString().toUtf8());
        return 1;
    }
    return 1;
}

QByteArray readLine(QProcess& process)
{
    const QDeadlineTimer deadline(3000);
    while (!process.canReadLine()) {
        if (!process.waitForReadyRead(static_cast<int>(deadline.remainingTime()))) {
            break;
        }
    }
    return process.readLine().trimmed();
}

void launch(QProcess& process, const QString& group, const QString& command)
{
    process.start(QCoreApplication::applicationFilePath(), {"--candidate", group, command});
}

QString legacyName(const QString& group)
{
#ifdef Q_OS_UNIX
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtime.isEmpty()) {
        return QDir(runtime).filePath(group);
    }
#endif
    return group;
}
}

class TestApplicationCommandServer : public QObject {
    Q_OBJECT

private slots:
    void init() {
        // Never connect to (or unlink) a production pipe, including on Windows
        // where the old server name lives outside the filesystem namespace.
        group = "acs-" + QUuid::createUuid().toString(QUuid::Id128).left(16);
    }

    void concurrentLaunchesDeliverToExactlyOneOwner() {
        QProcess first, second;
        launch(first, group, "show");
        launch(second, group, "translate-selection");
        QCOMPARE(readLine(first), "ready");
        QCOMPARE(readLine(second), "ready");
        for (auto* process : { &first, &second }) {
            process->write("\n");
            process->closeWriteChannel();
            // waitForReadyRead(first) only services first's write notifier;
            // release both children before waiting for either election result.
            QVERIFY(!process->bytesToWrite() || process->waitForBytesWritten(3000));
        }

        const auto firstResult = readLine(first);
        const auto secondResult = readLine(second);
        if (firstResult == "owner") {
            QCOMPARE(secondResult, "forwarded");
            QCOMPARE(readLine(first), "received translate-selection");
        } else {
            QCOMPARE(firstResult, "forwarded");
            QCOMPARE(secondResult, "owner");
            QCOMPARE(readLine(second), "received show");
        }
        for (auto* process : { &first, &second }) {
            QVERIFY(process->state() == QProcess::NotRunning || process->waitForFinished(3000));
            QCOMPARE(process->exitStatus(), QProcess::NormalExit);
            QCOMPARE(process->exitCode(), 0);
        }
    }

    void contenderWaitsThroughPreListenWindow() {
        // Reproduce the part of startup that is normally only a few system
        // calls long: the elected process owns its lock but has no endpoint.
        QString directory;
#ifdef Q_OS_UNIX
        directory = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
#endif
        if (directory.isEmpty()) {
            directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        }
        QVERIFY(QDir().mkpath(directory));
        QLockFile election(QDir(directory).filePath(group + ".lock"));
        QVERIFY(election.tryLock());

        QProcess contender;
        launch(contender, group, "show");
        QCOMPARE(readLine(contender), "ready");
        contender.write("\n");
        contender.closeWriteChannel();
        QVERIFY(!contender.bytesToWrite() || contender.waitForBytesWritten(3000));
        // Neither declaring itself owner nor immediately giving up is valid.
        QVERIFY(!contender.waitForReadyRead(50));

        QLocalServer winner;
        QVERIFY2(winner.listen(legacyName(group)), qPrintable(winner.errorString()));
        election.unlock();
        // Pump the receiving event loop before waiting on the sending process:
        // Windows can complete the pipe write only after the reader runs.
        QTRY_VERIFY(winner.hasPendingConnections());
        auto* connection = winner.nextPendingConnection();
        QTRY_VERIFY(connection->canReadLine());
        QCOMPARE(connection->readLine(), "show\n");
        QCOMPARE(readLine(contender), "forwarded");
        QVERIFY(contender.state() == QProcess::NotRunning || contender.waitForFinished(3000));
    }

    void crashLeavesElectionRecoverable() {
        QProcess crashed;
        launch(crashed, group, "show");
        QCOMPARE(readLine(crashed), "ready");
        crashed.write("\n");
        crashed.closeWriteChannel();
        QCOMPARE(readLine(crashed), "owner");
        crashed.kill(); // no QLockFile / QLocalServer destructors
        QVERIFY(crashed.waitForFinished(3000));

        ApplicationCommandServer next, sender;
        QCOMPARE(next.startOrForward("show", group), Result::Listening);
        QSignalSpy received(&next, &ApplicationCommandServer::commandReceived);
        QCOMPARE(sender.startOrForward("translate-screenshot", group), Result::Forwarded);
        QTRY_COMPARE(received.size(), 1);
        QCOMPARE(received.first().first().toString(), "translate-screenshot");
    }

    void sequentialLaunchesReleaseOwnership() {
        ApplicationCommandServer sender;
        for (int generation = 0; generation < 2; ++generation) {
            ApplicationCommandServer owner;
            QCOMPARE(owner.startOrForward("show", group), Result::Listening);
            QSignalSpy received(&owner, &ApplicationCommandServer::commandReceived);
            QCOMPARE(sender.startOrForward("translate-selection", group), Result::Forwarded);
            QTRY_COMPARE(received.size(), 1);
            QCOMPARE(received.first().first().toString(), "translate-selection");
        }
    }

    void runningLegacyServerIsNotDisplaced() {
#ifdef Q_OS_UNIX
        // macOS maps RuntimeLocation to Application Support; its test-mode
        // directory need not exist when this case runs on its own.
        const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        QVERIFY(runtime.isEmpty() || QDir().mkpath(runtime));
#endif
        QLocalServer legacy; // listening at the old name without a lock
        QVERIFY2(legacy.listen(legacyName(group)), qPrintable(legacy.errorString()));
        ApplicationCommandServer candidate;
        QCOMPARE(candidate.startOrForward("translate-selection", group), Result::Forwarded);
        QTRY_VERIFY(legacy.hasPendingConnections());
        auto* connection = legacy.nextPendingConnection();
        QTRY_VERIFY(connection->canReadLine());
        QCOMPARE(connection->readLine(), "translate-selection\n");
    }

    void emptyCommandIsRejected() {
        ApplicationCommandServer candidate;
        QCOMPARE(candidate.startOrForward("   ", group), Result::Failed);
        QVERIFY(!candidate.errorString().isEmpty());
    }

private:
    QString group;
};

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    const auto args = app.arguments();
    if (args.size() == 4 && args[1] == "--candidate") {
        return runCandidate(app, args[2], args[3]);
    }
    QTemporaryDir runtime(QDir::temp().filePath("acs-XXXXXX"));
    if (!runtime.isValid()) {
        return 1;
    }
    qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8()); // inherited by children
    TestApplicationCommandServer test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_applicationcommandserver.moc"
