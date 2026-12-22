#include "app/AutoStartManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
#ifdef Q_OS_WIN
constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kStartupApprovedKeyPath[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr wchar_t kValueName[] = L"TransAI";
#endif

#if defined(Q_OS_LINUX)
QString linuxAutostartFilePath()
{
    QString configRoot = qEnvironmentVariable("XDG_CONFIG_HOME").trimmed();
    if (configRoot.isEmpty()) {
        configRoot = QDir::home().filePath(QStringLiteral(".config"));
    }
    return QDir(configRoot).filePath(QStringLiteral("autostart/transai.desktop"));
}
#elif defined(Q_OS_MACOS)
QString macLaunchAgentPath()
{
    return QDir::home().filePath(QStringLiteral("Library/LaunchAgents/me.tinyx.TransAI.plist"));
}
#endif

QString escapeDesktopExecArg(const QString& arg)
{
    // Desktop Entry Specification: inside double quotes, escape \, ", $, `, and
    // double `%` so field codes are never expanded.
    QString out;
    out.reserve(arg.size() + 8);
    out.append(QLatin1Char('"'));
    for (const QChar ch : arg) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('"')
            || ch == QLatin1Char('$') || ch == QLatin1Char('`')) {
            out.append(QLatin1Char('\\'));
            out.append(ch);
        } else if (ch == QLatin1Char('%')) {
            out.append(QStringLiteral("%%"));
        } else {
            out.append(ch);
        }
    }
    out.append(QLatin1Char('"'));
    return out;
}

QString escapeXml(const QString& value)
{
    QString out;
    out.reserve(value.size());
    for (const QChar ch : value) {
        switch (ch.unicode()) {
        case '&': out.append(QStringLiteral("&amp;")); break;
        case '<': out.append(QStringLiteral("&lt;")); break;
        case '>': out.append(QStringLiteral("&gt;")); break;
        case '"': out.append(QStringLiteral("&quot;")); break;
        case '\'': out.append(QStringLiteral("&apos;")); break;
        default: out.append(ch); break;
        }
    }
    return out;
}
} // namespace

AutoStartManager::AutoStartManager(QObject* parent)
    : QObject(parent)
{
    refresh();
}

bool AutoStartManager::isSupported() const
{
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    return true;
#else
    return false;
#endif
}

bool AutoStartManager::isEnabled() const
{
    return m_enabled;
}

QString AutoStartManager::resolveExecutablePath(const QString& appFilePath,
                                                const QString& appImageEnv)
{
    const QString appImage = appImageEnv.trimmed();
    if (!appImage.isEmpty()) {
        return QDir::cleanPath(appImage);
    }
    return QDir::cleanPath(appFilePath.trimmed());
}

QString AutoStartManager::buildWindowsCommandLine(const QString& executablePath)
{
    QString nativePath = QDir::cleanPath(executablePath.trimmed());
    nativePath.replace(QLatin1Char('/'), QLatin1Char('\\'));
    nativePath.remove(QLatin1Char('"'));
    if (nativePath.isEmpty()) {
        return {};
    }
    return QStringLiteral("\"%1\" --background").arg(nativePath);
}

QString AutoStartManager::buildDesktopEntryContent(const QString& executablePath)
{
    const QString execPath = executablePath.trimmed();
    if (execPath.isEmpty()) {
        return {};
    }
    return QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Version=1.0\n"
        "Name=TransAI\n"
        "Comment=AI translation utility\n"
        "Exec=%1 --background\n"
        "Icon=transai\n"
        "Terminal=false\n"
        "Categories=Utility;\n"
        "StartupNotify=false\n"
        "X-GNOME-Autostart-enabled=true\n").arg(escapeDesktopExecArg(execPath));
}

QString AutoStartManager::buildMacPlistContent(const QString& executablePath)
{
    const QString execPath = executablePath.trimmed();
    if (execPath.isEmpty()) {
        return {};
    }
    return QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
        "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "    <key>Label</key>\n"
        "    <string>me.tinyx.TransAI</string>\n"
        "    <key>ProgramArguments</key>\n"
        "    <array>\n"
        "        <string>%1</string>\n"
        "        <string>--background</string>\n"
        "    </array>\n"
        "    <key>RunAtLoad</key>\n"
        "    <true/>\n"
        "</dict>\n"
        "</plist>\n").arg(escapeXml(execPath));
}

bool AutoStartManager::isWindowsStartupApprovedEnabled(const QByteArray& rawData)
{
    // Windows StartupApproved binary blobs start with 0x02/0x06 when enabled
    // and 0x03/0x07 when disabled in Task Manager (bit 0 indicates disabled).
    if (rawData.isEmpty()) {
        return true;
    }
    return (static_cast<unsigned char>(rawData.at(0)) & 0x01u) == 0u;
}

bool AutoStartManager::writeAutostartFile(const QString& filePath, const QString& content, QString* error)
{
    const QFileInfo info(filePath);
    if (!info.dir().exists() && !info.dir().mkpath(QStringLiteral("."))) {
        if (error) {
            *error = QStringLiteral("Could not create autostart directory");
        }
        return false;
    }
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) {
            *error = QStringLiteral("Could not write autostart entry");
        }
        return false;
    }
    file.write(content.toUtf8());
    if (!file.commit()) {
        if (error) {
            *error = QStringLiteral("Could not save autostart entry");
        }
        return false;
    }
    return true;
}

bool AutoStartManager::removeAutostartFile(const QString& filePath, QString* error)
{
    if (!QFile::exists(filePath)) {
        return true;
    }
    if (!QFile::remove(filePath)) {
        if (error) {
            *error = QStringLiteral("Could not remove autostart entry");
        }
        return false;
    }
    return true;
}

QString AutoStartManager::currentExecutablePath() const
{
#ifdef Q_OS_LINUX
    return resolveExecutablePath(QCoreApplication::applicationFilePath(),
                                 qEnvironmentVariable("APPIMAGE"));
#else
    return resolveExecutablePath(QCoreApplication::applicationFilePath(), QString());
#endif
}

void AutoStartManager::setLastError(const QString& error)
{
    if (m_lastError == error) {
        return;
    }
    m_lastError = error;
    emit lastErrorChanged();
}

void AutoStartManager::refresh()
{
    const bool next = querySystemEnabled();
    if (m_enabled != next) {
        m_enabled = next;
        emit enabledChanged();
    }
}

bool AutoStartManager::setEnabled(bool enabled)
{
    if (!isSupported()) {
        setLastError(QStringLiteral("Launch at login is not supported on this platform"));
        return false;
    }

    QString error;
    if (!applySystemEnabled(enabled, &error)) {
        setLastError(error.isEmpty()
                         ? QStringLiteral("Could not update launch-at-login setting")
                         : error);
        refresh();
        return false;
    }

    setLastError(QString());
    refresh();
    return m_enabled == enabled;
}

void AutoStartManager::syncWithPreference(bool preferredEnabled)
{
    if (!isSupported()) {
        return;
    }
    bool explicitlyDisabled = false;
    const bool systemEnabled = querySystemEnabled(&explicitlyDisabled);
    if (preferredEnabled) {
        if (explicitlyDisabled) {
            // Respect an explicit disable made in Windows Task Manager.
            refresh();
            return;
        }
        // Re-apply so a relocated portable folder or updated AppImage keeps
        // pointing at the currently running executable.
        QString ignored;
        applySystemEnabled(true, &ignored);
    } else if (systemEnabled) {
        QString ignored;
        applySystemEnabled(false, &ignored);
    }
    refresh();
}

bool AutoStartManager::querySystemEnabled(bool* explicitlyDisabled) const
{
    if (explicitlyDisabled) {
        *explicitlyDisabled = false;
    }
#ifdef Q_OS_WIN
    HKEY runKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_QUERY_VALUE, &runKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    const LONG queryResult = RegQueryValueExW(runKey, kValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(runKey);
    if (queryResult != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || size <= sizeof(wchar_t)) {
        return false;
    }

    HKEY approvedKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kStartupApprovedKeyPath, 0, KEY_QUERY_VALUE, &approvedKey) == ERROR_SUCCESS) {
        DWORD approvedType = 0;
        DWORD approvedSize = 0;
        if (RegQueryValueExW(approvedKey, kValueName, nullptr, &approvedType, nullptr, &approvedSize) == ERROR_SUCCESS
            && approvedType == REG_BINARY && approvedSize > 0 && approvedSize <= 64) {
            QByteArray raw(static_cast<qsizetype>(approvedSize), Qt::Uninitialized);
            if (RegQueryValueExW(approvedKey, kValueName, nullptr, &approvedType,
                                 reinterpret_cast<LPBYTE>(raw.data()), &approvedSize) == ERROR_SUCCESS) {
                if (!isWindowsStartupApprovedEnabled(raw)) {
                    RegCloseKey(approvedKey);
                    if (explicitlyDisabled) {
                        *explicitlyDisabled = true;
                    }
                    return false;
                }
            }
        }
        RegCloseKey(approvedKey);
    }
    return true;
#elif defined(Q_OS_LINUX)
    return QFileInfo::exists(linuxAutostartFilePath());
#elif defined(Q_OS_MACOS)
    return QFileInfo::exists(macLaunchAgentPath());
#else
    return false;
#endif
}

bool AutoStartManager::applySystemEnabled(bool enabled, QString* error)
{
#ifdef Q_OS_WIN
    HKEY runKey = nullptr;
    const LONG openRun = RegCreateKeyExW(
        HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr, REG_OPTION_NON_VOLATILE,
        KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &runKey, nullptr);
    if (openRun != ERROR_SUCCESS) {
        if (error) {
            *error = QStringLiteral("Could not open Windows startup registry key");
        }
        return false;
    }

    bool ok = false;
    if (enabled) {
        const QString cmd = buildWindowsCommandLine(currentExecutablePath());
        if (cmd.isEmpty()) {
            RegCloseKey(runKey);
            if (error) {
                *error = QStringLiteral("Could not determine the application path");
            }
            return false;
        }
        const std::wstring wide = cmd.toStdWString();
        const DWORD byteLen = static_cast<DWORD>((wide.size() + 1) * sizeof(wchar_t));
        const LONG setResult = RegSetValueExW(
            runKey, kValueName, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(wide.c_str()), byteLen);
        ok = (setResult == ERROR_SUCCESS);
        if (!ok && error) {
            *error = QStringLiteral("Could not register Windows startup entry");
        }
    } else {
        const LONG delResult = RegDeleteValueW(runKey, kValueName);
        ok = (delResult == ERROR_SUCCESS || delResult == ERROR_FILE_NOT_FOUND);
        if (!ok && error) {
            *error = QStringLiteral("Could not remove Windows startup entry");
        }
    }
    RegCloseKey(runKey);

    if (ok) {
        // Clear any stale Task Manager StartupApproved override so enabling
        // actually takes effect on the next Windows sign-in.
        HKEY approvedKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kStartupApprovedKeyPath, 0, KEY_SET_VALUE, &approvedKey) == ERROR_SUCCESS) {
            RegDeleteValueW(approvedKey, kValueName);
            RegCloseKey(approvedKey);
        }
    }
    return ok;
#elif defined(Q_OS_LINUX)
    const QString path = linuxAutostartFilePath();
    if (enabled) {
        const QString content = buildDesktopEntryContent(currentExecutablePath());
        if (content.isEmpty()) {
            if (error) {
                *error = QStringLiteral("Could not determine the application path");
            }
            return false;
        }
        return writeAutostartFile(path, content, error);
    }
    return removeAutostartFile(path, error);
#elif defined(Q_OS_MACOS)
    const QString path = macLaunchAgentPath();
    if (enabled) {
        const QString content = buildMacPlistContent(currentExecutablePath());
        if (content.isEmpty()) {
            if (error) {
                *error = QStringLiteral("Could not determine the application path");
            }
            return false;
        }
        return writeAutostartFile(path, content, error);
    }
    return removeAutostartFile(path, error);
#else
    Q_UNUSED(enabled);
    if (error) {
        *error = QStringLiteral("Launch at login is not supported on this platform");
    }
    return false;
#endif
}
