import QtQuick
import Qt.labs.platform

SystemTrayIcon {
    id: tray
    visible: true
    icon.source: Qt.platform.os === "macos" ? "qrc:///res/tray.png" : "qrc:///res/tray-color.png"
    signal command(string name)
    signal checkForUpdates()
    signal quitRequested()

    menu: Menu {
        MenuItem {
            text: I18n.t("Translate selection")
            onTriggered: tray.command("translate-selection")
        }
        MenuItem {
            text: I18n.t("Translate screenshot")
            onTriggered: tray.command("translate-screenshot")
        }
        MenuItem {
            text: I18n.t("Extract text")
            onTriggered: tray.command("extract-text")
        }
        MenuItem {
            text: I18n.t("Show")
            onTriggered: tray.command("show")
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
        if (reason !== SystemTrayIcon.Context) tray.command("show")
    }
}
