import QtQuick
import QtQuick.Controls
import ".."

// "General" card: UI display language and launch-at-login toggle.
SectionCard {
    id: section
    title: I18n.t("General")

    readonly property bool hasAutoStart: typeof autoStartManager !== "undefined" && autoStartManager !== null
    readonly property bool autoStartSupported: hasAutoStart && autoStartManager.supported
    property alias languageIndex: languageCombo.currentIndex
    property alias autoStartEnabled: autoStartSwitch.checked
    property string autoStartError: ""

    // User picked an entry (onActivated never fires for programmatic
    // restores, so this needs no ready-gate).
    signal languageActivated()
    signal autoStartToggled(bool enabled)

    SettingsRow {
        label: I18n.t("DISPLAY LANGUAGE")

        ThemedComboBox {
            id: languageCombo
            width: parent.width
            // Language names always stay in their native language.
            model: ["English", "简体中文"]
            onActivated: section.languageActivated()
        }
    }

    SettingsRow {
        visible: section.autoStartSupported
        label: I18n.t("LAUNCH AT LOGIN")

        Row {
            width: parent.width
            spacing: 10

            ThemedSwitch {
                id: autoStartSwitch
                anchors.verticalCenter: parent.verticalCenter
                accessibleLabel: I18n.t("Start silently in the system tray at login")
                onToggled: function(newChecked) {
                    section.autoStartToggled(newChecked)
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, parent.width - autoStartSwitch.width - 10)
                text: I18n.t("Start silently in the system tray at login")
                color: ThemeColors.secondaryForeground
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }
    }

    Text {
        width: parent.width
        leftPadding: section.fieldColumnX
        visible: section.autoStartError.length > 0
        text: I18n.t(section.autoStartError)
        color: ThemeColors.error
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        lineHeight: 1.35
    }
}
