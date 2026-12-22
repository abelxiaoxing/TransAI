#ifndef AUTO_START_MANAGER_H
#define AUTO_START_MANAGER_H

#include <QObject>
#include <QString>

// Manages launch-at-login registration across Windows (HKCU Run +
// StartupApproved), Linux (XDG autostart .desktop), and macOS (LaunchAgents).
// Registered commands always pass `--background` so the app starts quietly in
// the system tray.
class AutoStartManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool supported READ isSupported CONSTANT)
    Q_PROPERTY(bool enabled READ isEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit AutoStartManager(QObject* parent = nullptr);

    bool isSupported() const;
    bool isEnabled() const;
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE bool setEnabled(bool enabled);
    Q_INVOKABLE void refresh();
    // Keeps the OS registration aligned with the persisted preference (for
    // example, updating the path after the user moves a portable folder or
    // replaces an AppImage) without overriding an explicit OS-level disable.
    Q_INVOKABLE void syncWithPreference(bool preferredEnabled);

    // Pure formatting helpers (unit-tested).
    static QString resolveExecutablePath(const QString& appFilePath,
                                         const QString& appImageEnv);
    static QString buildWindowsCommandLine(const QString& executablePath);
    static QString buildDesktopEntryContent(const QString& executablePath);
    static QString buildMacPlistContent(const QString& executablePath);
    static bool isWindowsStartupApprovedEnabled(const QByteArray& rawData);

    // Linux/macOS file-backend helpers exposed for deterministic testing.
    static bool writeAutostartFile(const QString& filePath, const QString& content, QString* error = nullptr);
    static bool removeAutostartFile(const QString& filePath, QString* error = nullptr);

signals:
    void enabledChanged();
    void lastErrorChanged();

private:
    QString currentExecutablePath() const;
    void setLastError(const QString& error);
    bool querySystemEnabled(bool* explicitlyDisabled = nullptr) const;
    bool applySystemEnabled(bool enabled, QString* error);

    bool m_enabled = false;
    QString m_lastError;
};

#endif // AUTO_START_MANAGER_H
