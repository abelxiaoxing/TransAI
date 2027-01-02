import QtQuick
import Qt.labs.platform

SystemTrayIcon {
    id: tray
    property bool hotkeysSupported: true
    visible: true
    icon.source: Qt.platform.os === "macos" ? "qrc:///res/tray.png" : "qrc:///res/tray-color.png"
    signal command(string name)
    signal toggleWindow()
    signal openSettings()
    signal checkForUpdates()
    signal quitRequested()

    function notify(title, message) {
        if (supportsMessages) {
            showMessage(title, message, SystemTrayIcon.Information, 4000)
        }
    }

    function labelWithShortcut(label, shortcut) {
        return tray.hotkeysSupported && shortcut && shortcut.length > 0
            ? (label + " (" + shortcut + ")")
            : label
    }

    menu: Menu {
        MenuItem {
            text: tray.labelWithShortcut(I18n.t("Translate selection"), setting.shortCut)
            onTriggered: tray.command("translate-selection")
        }
        MenuItem {
            text: tray.labelWithShortcut(I18n.t("Translate screenshot"), setting.screenshotShortCut)
            onTriggered: tray.command("translate-screenshot")
        }
        MenuItem {
            text: tray.labelWithShortcut(I18n.t("Extract text"), setting.extractTextShortCut)
            onTriggered: tray.command("extract-text")
        }
        MenuItem {
            text: I18n.t("Show")
            onTriggered: tray.command("show")
        }
        MenuItem {
            text: I18n.t("Settings")
            onTriggered: tray.openSettings()
        }
        MenuItem {
            text: I18n.t("Check for Updates")
            onTriggered: tray.checkForUpdates()
        }
        MenuItem {
            text: I18n.t("Quit")
            onTriggered: tray.quitRequested()
        }
    }
    onActivated: reason => {
        if (reason !== SystemTrayIcon.Context) tray.toggleWindow()
    }
}
