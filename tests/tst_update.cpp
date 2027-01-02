#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include "ScriptedHttpServer.h"
#include "settings/Setting.h"
#include "update/UpdateLogic.h"
#include "update/UpdateService.h"

namespace {
QByteArray makeFakeZipPayload(const QByteArray& content)
{
    QByteArray out = QByteArray::fromHex("504b0304");
    out.append(content);
    return out;
}

QString sha256Hex(const QByteArray& data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}
} // namespace

class TestUpdate : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(
            QStringLiteral("TransAI-update-test-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
    }

    void cleanup()
    {
        const QString cfg = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        if (!cfg.isEmpty()) {
            QDir(cfg).removeRecursively();
        }
        const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        if (!cache.isEmpty()) {
            QDir(cache).removeRecursively();
        }
    }

    void versionComparisonHandlesSemVerAndPreRelease()
    {
        QCOMPARE(UpdateLogic::normalizeVersion(QStringLiteral("v1.0.0")), QStringLiteral("1.0.0"));
        QCOMPARE(UpdateLogic::compareVersions(QStringLiteral("v1.0.0"), QStringLiteral("1.0.0")), 0);
        QVERIFY(UpdateLogic::isNewerVersion(QStringLiteral("1.0.0"), QStringLiteral("v1.0.1")));
        QVERIFY(UpdateLogic::isNewerVersion(QStringLiteral("1.0.9"), QStringLiteral("1.0.10")));
        QVERIFY(UpdateLogic::isNewerVersion(QStringLiteral("1.0.0-rc.1"), QStringLiteral("1.0.0")));
        QVERIFY(!UpdateLogic::isNewerVersion(QStringLiteral("1.0.0"), QStringLiteral("1.0.0-rc.1")));
        QVERIFY(!UpdateLogic::isNewerVersion(QStringLiteral("1.2.0"), QStringLiteral("1.1.9")));
        QVERIFY(!UpdateLogic::isNewerVersion(QStringLiteral("1.0.0"), QStringLiteral("not-a-version")));
    }

    void manifestAndSha256SumsParsing()
    {
        const QByteArray manifest = QJsonDocument(QJsonObject{
            {"version", "1.1.0"},
            {"tag", "v1.1.0"},
            {"releaseUrl", "https://github.com/abelxiaoxing/TransAI/releases/tag/v1.1.0"},
            {"notesZh", "新增自动更新"},
            {"notesEn", "Added auto-update"},
            {"mirrors", QJsonArray{"https://mirror.example.com"}},
            {"assets", QJsonObject{
                {"windows-x64", QJsonObject{
                    {"name", "TransAI-v1.1.0-win64.zip"},
                    {"url", "https://github.com/abelxiaoxing/TransAI/releases/download/v1.1.0/TransAI-v1.1.0-win64.zip"},
                    {"sha256", "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"},
                    {"size", 12345},
                    {"kind", "zip"}
                }}
            }}
        }).toJson(QJsonDocument::Compact);
        UpdateLogic::UpdateRelease rel;
        QString err;
        QVERIFY2(UpdateLogic::parseManifestJson(manifest, &rel, &err), qPrintable(err));
        QCOMPARE(rel.version, QStringLiteral("1.1.0"));
        QCOMPARE(rel.notesZh, QStringLiteral("新增自动更新"));
        QCOMPARE(rel.notesEn, QStringLiteral("Added auto-update"));
        QCOMPARE(rel.extraMirrors, QStringList{QStringLiteral("https://mirror.example.com/")});
        QVERIFY(rel.assets.contains(QStringLiteral("windows-x64")));
        QCOMPARE(rel.assets.value(QStringLiteral("windows-x64")).size, 12345);

        const QByteArray sums =
            "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef  dist/TransAI-v1.1.0-win64.zip\n"
            "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210 *TransAI-v1.1.0-linux-x86_64.AppImage\n";
        const auto parsed = UpdateLogic::parseSha256Sums(sums);
        QCOMPARE(parsed.value(QStringLiteral("TransAI-v1.1.0-win64.zip")),
                 QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
        QCOMPARE(parsed.value(QStringLiteral("TransAI-v1.1.0-linux-x86_64.AppImage")),
                 QStringLiteral("fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"));
    }

    void mirrorCandidateBuildingAndSafety()
    {
        const QString target = QStringLiteral("https://github.com/abelxiaoxing/TransAI/releases/download/v1.0.0/pkg.zip");

        const auto direct = UpdateLogic::buildCandidateUrls(target, QStringLiteral("direct"), QStringLiteral("https://evil.example/"));
        QCOMPARE(direct.size(), 1);
        QCOMPARE(direct.first().url.toString(), target);
        QVERIFY(direct.first().prefix.isEmpty());

        const auto custom = UpdateLogic::buildCandidateUrls(target, QStringLiteral("custom"), QStringLiteral("https://proxy.example.com"));
        QCOMPARE(custom.size(), 2);
        QCOMPARE(custom[0].url.toString(), QStringLiteral("https://proxy.example.com/") + target);
        QCOMPARE(custom[1].url.toString(), target);

        const auto customTemplate = UpdateLogic::buildCandidateUrls(target, QStringLiteral("custom"), QStringLiteral("https://proxy.example.com/fetch?u={url}"));
        QCOMPARE(customTemplate[0].url.toString(), QStringLiteral("https://proxy.example.com/fetch?u=") + target);

        // Reject unsafe schemes.
        QVERIFY(UpdateLogic::normalizeMirrorPrefix(QStringLiteral("file:///etc/passwd")).isEmpty());
        QVERIFY(UpdateLogic::normalizeMirrorPrefix(QStringLiteral("javascript:alert(1)")).isEmpty());

        // Auto mode puts preferred mirror first, deduplicates, and ends with direct.
        const auto autoList = UpdateLogic::buildCandidateUrls(
            target, QStringLiteral("auto"), QString(),
            QStringLiteral("https://hk.gh-proxy.org/"),
            {QStringLiteral("https://extra.example.com/")});
        QVERIFY(autoList.size() >= 4);
        QCOMPARE(autoList.first().prefix, QStringLiteral("https://hk.gh-proxy.org/"));
        QCOMPARE(autoList[1].prefix, QStringLiteral("https://extra.example.com/"));
        QVERIFY(autoList.last().prefix.isEmpty());
    }

    void packageVerificationRejectsHtmlAndCorruptChecksums()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());

        const QString htmlPath = QDir(temp.path()).filePath(QStringLiteral("bad.zip"));
        {
            QFile f(htmlPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("<html><body>502 Bad Gateway</body></html>");
        }
        QString err;
        QVERIFY(!UpdateLogic::verifyDownloadedPackage(
            htmlPath, QStringLiteral("zip"), sha256Hex("<html><body>502 Bad Gateway</body></html>"), 0, &err));
        QVERIFY(err.contains(QStringLiteral("ZIP")));

        const QByteArray goodZip = makeFakeZipPayload("transai-binary-payload");
        const QString goodPath = QDir(temp.path()).filePath(QStringLiteral("good.zip"));
        {
            QFile f(goodPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(goodZip);
        }
        QVERIFY(!UpdateLogic::verifyDownloadedPackage(
            goodPath, QStringLiteral("zip"),
            QStringLiteral("0000000000000000000000000000000000000000000000000000000000000000"),
            goodZip.size(), &err));
        QVERIFY(err.contains(QStringLiteral("checksum")));

        QVERIFY2(UpdateLogic::verifyDownloadedPackage(
            goodPath, QStringLiteral("zip"), sha256Hex(goodZip), goodZip.size(), &err), qPrintable(err));

        // Windows .exe installer header (MZ) verification + HTML rejection.
        const QByteArray fakeExe = QByteArrayLiteral("MZ\x90\x00transai-inno-setup-payload");
        const QString exePath = QDir(temp.path()).filePath(QStringLiteral("setup.exe"));
        {
            QFile f(exePath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(fakeExe);
        }
        QVERIFY2(UpdateLogic::verifyDownloadedPackage(
            exePath, QStringLiteral("exe"), sha256Hex(fakeExe), fakeExe.size(), &err), qPrintable(err));
        QVERIFY(!UpdateLogic::verifyDownloadedPackage(
            htmlPath, QStringLiteral("exe"), sha256Hex("<html><body>502 Bad Gateway</body></html>"), 0, &err));
        QVERIFY(err.contains(QStringLiteral("installer")));

        // GitHub API fallback prefers win64-setup.exe over win64.zip.
        const QByteArray apiJson = QJsonDocument(QJsonObject{
            {"tag_name", "v1.2.0"},
            {"assets", QJsonArray{
                QJsonObject{
                    {"name", "TransAI-v1.2.0-win64.zip"},
                    {"browser_download_url", "https://github.com/abelxiaoxing/TransAI/releases/download/v1.2.0/TransAI-v1.2.0-win64.zip"},
                    {"size", 50000000}
                },
                QJsonObject{
                    {"name", "TransAI-v1.2.0-win64-setup.exe"},
                    {"browser_download_url", "https://github.com/abelxiaoxing/TransAI/releases/download/v1.2.0/TransAI-v1.2.0-win64-setup.exe"},
                    {"size", 28000000}
                }
            }}
        }).toJson(QJsonDocument::Compact);
        UpdateLogic::UpdateRelease apiRel;
        QVERIFY2(UpdateLogic::parseGitHubReleaseApiJson(apiJson, &apiRel, &err), qPrintable(err));
        QCOMPARE(apiRel.assets.value(QStringLiteral("windows-x64")).kind, QStringLiteral("exe"));
        QCOMPARE(apiRel.assets.value(QStringLiteral("windows-x64")).name, QStringLiteral("TransAI-v1.2.0-win64-setup.exe"));
    }

    void locateExtractedPayloadFindsNestedOrFlatRoot()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString nested = QDir(temp.path()).filePath(QStringLiteral("TransAI-v1.0.1-win64"));
        QVERIFY(QDir().mkpath(nested));
        QFile exe(QDir(nested).filePath(QStringLiteral("TransAI.exe")));
        QVERIFY(exe.open(QIODevice::WriteOnly));
        exe.write("MZ");
        exe.close();

        QCOMPARE(UpdateLogic::locateExtractedPayloadRoot(temp.path(), QStringLiteral("TransAI.exe")),
                 QDir(nested).absolutePath());
    }

    void endToEndSilentCheckSkipAndMirrorFailover()
    {
        FakeChatServer goodOrigin;
        FakeChatServer badMirror;
        QVERIFY(goodOrigin.start());
        QVERIFY(badMirror.start());

        const QByteArray validZip = makeFakeZipPayload("valid-transai-update-bytes-1234567890");
        const QByteArray corruptZip = makeFakeZipPayload("corrupt-bytes-wrong-hash-1234567890!!");
        const QString validHash = sha256Hex(validZip);

        const QString assetUrl = QStringLiteral("http://127.0.0.1:%1/download/TransAI-v1.1.0-win64.zip")
            .arg(goodOrigin.port());
        const QJsonObject manifestObj{
            {"version", "1.1.0"},
            {"tag", "v1.1.0"},
            {"notesZh", "测试更新说明"},
            {"notesEn", "Test release notes"},
            {"assets", QJsonObject{
                {"windows-x64", QJsonObject{
                    {"name", "TransAI-v1.1.0-win64.zip"},
                    {"url", assetUrl},
                    {"sha256", validHash},
                    {"size", static_cast<qint64>(validZip.size())},
                    {"kind", "zip"}
                }}
            }}
        };
        const QByteArray manifestBytes = QJsonDocument(manifestObj).toJson(QJsonDocument::Compact);

        // Configure custom mirror -> badMirror first, fallback -> goodOrigin direct.
        Setting setting;
        setting.updateMirrorMode(QStringLiteral("custom"));
        setting.updateCustomMirror(QStringLiteral("http://127.0.0.1:%1/proxy/").arg(badMirror.port()));
        setting.updateConfig();

        UpdateService service(&setting);
        service.setCurrentVersionOverride(QStringLiteral("1.0.0"));
        service.setPlatformAssetKeyOverride(QStringLiteral("windows-x64"));
        service.setInstallTargetOverride(QDir::tempPath(), true);
        service.setSkipRestartForTesting(true);
        service.setManifestUrlOverride(
            QStringLiteral("http://127.0.0.1:%1/latest.json").arg(goodOrigin.port()));
        service.setGitHubApiUrlOverride(
            QStringLiteral("http://127.0.0.1:%1/api-unused").arg(goodOrigin.port()));

        // 1) Silent startup check: badMirror fails with 502 HTML -> falls back to goodOrigin.
        badMirror.responses << ScriptedResponse{502, "Bad Gateway", "text/html", "<html>oops</html>"};
        goodOrigin.responses << ScriptedResponse{200, "OK", "application/json", manifestBytes};

        QSignalSpy promptSpy(&service, &UpdateService::autoUpdatePromptRequested);
        service.checkForUpdates(true);
        QTRY_COMPARE(service.state(), UpdateService::UpdateAvailable);
        QCOMPARE(promptSpy.count(), 1);
        QCOMPARE(service.latestVersion(), QStringLiteral("1.1.0"));

        // 2) Skipping this version suppresses future silent prompts.
        service.skipCurrentUpdate();
        QCOMPARE(setting.skippedUpdateVersion(), QStringLiteral("1.1.0"));

        badMirror.responses << ScriptedResponse{502, "Bad Gateway", "text/html", "<html>oops</html>"};
        goodOrigin.responses << ScriptedResponse{200, "OK", "application/json", manifestBytes};
        service.checkForUpdates(true);
        QTRY_COMPARE(service.state(), UpdateService::UpdateAvailable);
        QCOMPARE(promptSpy.count(), 1); // No second silent prompt!

        // 2b) Manual tray check ignores skippedUpdateVersion and reports via trayCheckFinished.
        QSignalSpy traySpy(&service, &UpdateService::trayCheckFinished);
        badMirror.responses << ScriptedResponse{502, "Bad Gateway", "text/html", "<html>oops</html>"};
        goodOrigin.responses << ScriptedResponse{200, "OK", "application/json", manifestBytes};
        service.checkForUpdatesFromTray();
        QTRY_COMPARE(traySpy.count(), 1);
        QCOMPARE(traySpy.first().at(0).toString(), QStringLiteral("update-available"));
        QCOMPARE(traySpy.first().at(1).toString(), QStringLiteral("1.1.0"));

        // 3) Download failover: badMirror serves a corrupted ZIP with wrong SHA256 ->
        //    UpdateService rejects it and seamlessly falls back to goodOrigin.
        badMirror.responses << ScriptedResponse{200, "OK", "application/octet-stream", corruptZip};
        goodOrigin.responses << ScriptedResponse{200, "OK", "application/octet-stream", validZip};

        QSignalSpy verifiedSpy(&service, &UpdateService::packageVerified);
        service.startUpdate();
        QTRY_COMPARE_WITH_TIMEOUT(verifiedSpy.count(), 1, 5000);
        QCOMPARE(service.state(), UpdateService::Installing);
        QVERIFY(QFile::exists(service.lastVerifiedPackagePath()));
        QFile::remove(service.lastVerifiedPackagePath());
    }

    void settingPersistsAutoStartAndUpdatePreferences()
    {
        {
            Setting s;
            QCOMPARE(s.autoStart(), false);
            QCOMPARE(s.autoCheckUpdates(), true);
            QCOMPARE(s.updateMirrorMode(), QStringLiteral("auto"));

            s.autoStart(true);
            s.autoCheckUpdates(false);
            s.updateMirrorMode(QStringLiteral("custom"));
            s.updateCustomMirror(QStringLiteral("https://my-proxy.example/"));
            s.skippedUpdateVersion(QStringLiteral("1.2.3"));
            s.updateConfig();
        }
        {
            Setting reloaded;
            QCOMPARE(reloaded.autoStart(), true);
            QCOMPARE(reloaded.autoCheckUpdates(), false);
            QCOMPARE(reloaded.updateMirrorMode(), QStringLiteral("custom"));
            QCOMPARE(reloaded.updateCustomMirror(), QStringLiteral("https://my-proxy.example/"));
            QCOMPARE(reloaded.skippedUpdateVersion(), QStringLiteral("1.2.3"));
        }
    }
};

QTEST_MAIN(TestUpdate)
#include "tst_update.moc"
