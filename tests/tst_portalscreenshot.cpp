#include <QCoreApplication>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtTest>

#include "capture/PortalScreenshotBackend.h"

namespace {
const QString serviceName = QStringLiteral("org.freedesktop.portal.Desktop");
const QString desktopPath = QStringLiteral("/org/freedesktop/portal/desktop");

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
}
} // namespace

// The private daemon activates a second copy of this executable as the portal.
class TestPortal : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Screenshot")
public:
    explicit TestPortal(const QString& imagePath) : imageUri(QUrl::fromLocalFile(imagePath).toString()) {}

public slots:
    QDBusObjectPath Screenshot(const QString&, const QVariantMap& options)
    {
        const QString token = options.value("handle_token").toString();
        if (token.isEmpty() || !options.value("interactive").toBool()) {
            sendErrorReply(QDBusError::InvalidArgs, "Expected an interactive screenshot and a handle token");
            return {};
        }
        const QString sender = message().service().mid(1).replace('.', '_');
        const QString path = desktopPath + "/request/" + sender + '/' + token;
        auto response = QDBusMessage::createSignal(path, "org.freedesktop.portal.Request", "Response");
        if (firstCall.type() == QDBusMessage::InvalidMessage) {
            // A quick cancellation, before the Screenshot method returns its handle.
            setDelayedReply(true);
            firstCall = message();
            response.setArguments({1u, QVariantMap{}});
        } else {
            // Only now finish the obsolete method call. A late error must not
            // abort this new request or generate an extra terminal notification.
            connection().send(firstCall.createErrorReply(QDBusError::Failed, "Obsolete request"));
            response.setArguments({0u, QVariantMap{{"uri", imageUri}}});
        }
        connection().send(response);
        return QDBusObjectPath(path);
    }

private:
    QString imageUri;
    QDBusMessage firstCall;
};

class TestPortalScreenshot : public QObject {
    Q_OBJECT
private slots:
    void activatesPortalAndAcceptsEarlyResponse();
    void cleanupTestCase();

private:
    QTemporaryDir directory;
    QProcess daemon;
};

void TestPortalScreenshot::activatesPortalAndAcceptsEarlyResponse()
{
    const QString executable = QStandardPaths::findExecutable("dbus-daemon");
    if (executable.isEmpty()) QSKIP("dbus-daemon is required for the private activation test");
    QVERIFY(directory.isValid());
    QString helper = QCoreApplication::applicationFilePath();
    helper.replace('\\', "\\\\").replace('"', "\\\"");
    QVERIFY(writeFile(directory.filePath(serviceName + ".service"),
        "[D-BUS Service]\nName=" + serviceName.toUtf8() + "\nExec=\"" + helper.toUtf8() + "\" --portal-service\n"));
    // No system service directories: even on a desktop this cannot open a real portal.
    const QString config = directory.filePath("bus.conf");
    QVERIFY(writeFile(config,
        "<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen><servicedir>"
        + directory.path().toHtmlEscaped().toUtf8()
        + "</servicedir><policy context=\"default\"><allow own=\"*\"/><allow send_destination=\"*\"/>"
          "<allow receive_sender=\"*\"/></policy></busconfig>"));
    daemon.start(executable, {"--nofork", "--print-address=1", "--config-file=" + config});
    QVERIFY2(daemon.waitForStarted(3000), qPrintable(daemon.errorString()));
    QTRY_VERIFY_WITH_TIMEOUT(daemon.canReadLine(), 3000);
    const QByteArray address = daemon.readLine().trimmed();
    QVERIFY(address.startsWith("unix:"));
    qputenv("DBUS_SESSION_BUS_ADDRESS", address);
    const auto bus = QDBusConnection::sessionBus();
    QVERIFY(bus.isConnected());
    // Also verify that Qt did not cache a different session bus before qputenv.
    const auto probe = QDBusConnection::connectToBus(QString::fromUtf8(address), "private-probe");
    QVERIFY(probe.isConnected());
    const QDBusReply<QString> expectedId = probe.interface()->call("GetId");
    const QDBusReply<QString> sessionId = bus.interface()->call("GetId");
    QVERIFY(expectedId.isValid() && sessionId.isValid());
    QCOMPARE(sessionId.value(), expectedId.value());
    const auto owned = bus.interface()->isServiceRegistered(serviceName);
    QVERIFY(owned.isValid() && !owned.value());

    PortalScreenshotBackend backend;
    QSignalSpy canceled(&backend, &PortalScreenshotBackend::captureCanceled);
    QSignalSpy images(&backend, &PortalScreenshotBackend::imageCaptured);
    QSignalSpy failures(&backend, &PortalScreenshotBackend::captureFailed);
    connect(&backend, &PortalScreenshotBackend::captureCanceled, &backend, &PortalScreenshotBackend::captureInteractive);
    backend.captureInteractive();
    QTRY_VERIFY_WITH_TIMEOUT(!images.isEmpty() || !failures.isEmpty(), 5000);
    QVERIFY2(failures.isEmpty(), qPrintable(failures.value(0).value(0).toString()));
    QCOMPARE(canceled.size(), 1);
    QCOMPARE(images.size(), 1);
    const QImage image = images.first().first().value<QImage>();
    QCOMPARE(image.size(), QSize(24, 12));
    QCOMPARE(image.pixelColor(8, 4), QColor(Qt::darkYellow));
}

void TestPortalScreenshot::cleanupTestCase()
{
    if (daemon.state() != QProcess::NotRunning) {
        daemon.terminate();
        QVERIFY(daemon.waitForFinished(3000));
    }
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains("--portal-service")) {
        QTemporaryDir files;
        const QString path = files.filePath("screenshot.png");
        QImage image(24, 12, QImage::Format_RGB32);
        image.fill(Qt::darkYellow);
        if (!files.isValid() || !image.save(path)) return 1;
        // Use only the bus that launched us, never the desktop's default bus.
        const auto address = qEnvironmentVariable("DBUS_STARTER_ADDRESS");
        if (address.isEmpty()) return 1;
        auto bus = QDBusConnection::connectToBus(address, "activated-service");
        TestPortal portal(path);
        if (!bus.registerObject(desktopPath, &portal, QDBusConnection::ExportAllSlots)
                || !bus.registerService(serviceName)) return 1;
        bus.connect({}, "/org/freedesktop/DBus/Local", "org.freedesktop.DBus.Local", "Disconnected", &app, SLOT(quit()));
        QTimer::singleShot(10000, &app, &QCoreApplication::quit);
        return app.exec();
    }
    TestPortalScreenshot test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_portalscreenshot.moc"
