#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "app/AutoStartManager.h"

class TestAutoStart : public QObject
{
    Q_OBJECT

private slots:
    void resolveExecutablePrefersAppImage()
    {
        QCOMPARE(AutoStartManager::resolveExecutablePath(
                     QStringLiteral("/tmp/.mount_TransAI/usr/bin/TransAI"),
                     QStringLiteral("/home/user/Apps/TransAI.AppImage")),
                 QStringLiteral("/home/user/Apps/TransAI.AppImage"));
        QCOMPARE(AutoStartManager::resolveExecutablePath(
                     QStringLiteral("/usr/local/bin/TransAI"),
                     QString()),
                 QStringLiteral("/usr/local/bin/TransAI"));
    }

    void windowsCommandLineQuotesAndNormalizes()
    {
        const QString cmd = AutoStartManager::buildWindowsCommandLine(
            QStringLiteral("C:/Program Files/TransAI/TransAI.exe"));
        QCOMPARE(cmd, QStringLiteral("\"C:\\Program Files\\TransAI\\TransAI.exe\" --background"));

        const QString stripped = AutoStartManager::buildWindowsCommandLine(
            QStringLiteral("C:/Tools/\"TransAI\"/TransAI.exe"));
        QCOMPARE(stripped, QStringLiteral("\"C:\\Tools\\TransAI\\TransAI.exe\" --background"));
    }

    void desktopEntryEscapesSpecialCharacters()
    {
        const QString content = AutoStartManager::buildDesktopEntryContent(
            QStringLiteral("/home/user/My Apps/TransAI $100% \"beta\""));
        QVERIFY(content.contains(QStringLiteral("[Desktop Entry]")));
        QVERIFY(content.contains(QStringLiteral("X-GNOME-Autostart-enabled=true")));
        QVERIFY(content.contains(QStringLiteral("Exec=\"/home/user/My Apps/TransAI \\$100%% \\\"beta\\\"\" --background")));
    }

    void macPlistEscapesXml()
    {
        const QString plist = AutoStartManager::buildMacPlistContent(
            QStringLiteral("/Applications/TransAI & Tools.app/Contents/MacOS/TransAI"));
        QVERIFY(plist.contains(QStringLiteral("<string>/Applications/TransAI &amp; Tools.app/Contents/MacOS/TransAI</string>")));
        QVERIFY(plist.contains(QStringLiteral("<string>--background</string>")));
        QVERIFY(plist.contains(QStringLiteral("<key>RunAtLoad</key>")));
    }

    void startupApprovedBitDecoding()
    {
        QVERIFY(AutoStartManager::isWindowsStartupApprovedEnabled(QByteArray()));
        QVERIFY(AutoStartManager::isWindowsStartupApprovedEnabled(QByteArray::fromHex("020000000000000000000000")));
        QVERIFY(AutoStartManager::isWindowsStartupApprovedEnabled(QByteArray::fromHex("060000000000000000000000")));
        QVERIFY(!AutoStartManager::isWindowsStartupApprovedEnabled(QByteArray::fromHex("030000001234567890abcdef")));
        QVERIFY(!AutoStartManager::isWindowsStartupApprovedEnabled(QByteArray::fromHex("070000001234567890abcdef")));
    }

    void autostartFileWriteAndRemove()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString filePath = QDir(temp.path()).filePath(QStringLiteral("nested/autostart/transai.desktop"));
        const QString body = AutoStartManager::buildDesktopEntryContent(QStringLiteral("/opt/TransAI/bin/TransAI"));
        QString err;
        QVERIFY2(AutoStartManager::writeAutostartFile(filePath, body, &err), qPrintable(err));
        QVERIFY(QFile::exists(filePath));

        QFile readBack(filePath);
        QVERIFY(readBack.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(readBack.readAll()), body);
        readBack.close();

        QVERIFY2(AutoStartManager::removeAutostartFile(filePath, &err), qPrintable(err));
        QVERIFY(!QFile::exists(filePath));
        // Removing a non-existent file is idempotent.
        QVERIFY2(AutoStartManager::removeAutostartFile(filePath, &err), qPrintable(err));
    }
};

QTEST_GUILESS_MAIN(TestAutoStart)
#include "tst_autostart.moc"
