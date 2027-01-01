import QtQuick
import QtQuick.Controls
import ".."

// "General" card: UI display language and launch-at-login toggle.
SectionCard {
    id: section
    title: I18n.t("General")

    readonly property bool hasAutoStart: typeof autoStartManager !== "undefined" && autoStartManager !== null
    readonly property bool autoStartSupported: hasAutoStart && autoStartManager.supported
    readonly property bool followCursorSupported: typeof windowDismiss !== "undefined"
        && windowDismiss !== null && windowDismiss.followCursorSupported
    property alias languageIndex: languageCombo.currentIndex
    property alias autoStartEnabled: autoStartSwitch.checked
    property bool followCursorEnabled: false
    property string autoStartError: ""

    // User picked an entry (onActivated never fires for programmatic
    // restores, so this needs no ready-gate).
    signal languageActivated()
    signal autoStartToggled(bool enabled)
    signal followCursorToggled(bool enabled)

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
        visible: section.followCursorSupported
        label: I18n.t("POPUP POSITION")

        Rectangle {
            width: parent.width
            height: 34
            radius: 8
            color: ThemeColors.fieldColor
            border.width: 1
            border.color: ThemeColors.border

            Row {
                anchors.fill: parent
                anchors.margins: 3
                spacing: 3

                Repeater {
                    model: [
                        { label: I18n.t("Last position"), follow: false },
                        { label: I18n.t("Near mouse cursor"), follow: true }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool selected: section.followCursorEnabled === modelData.follow
                        width: (parent.width - 3) / 2
                        height: parent.height
                        radius: 6
                        color: selected ? ThemeColors.accentSoft
                             : (segArea.containsMouse ? ThemeColors.controlHover : "transparent")
                        border.width: selected ? 1 : 0
                        border.color: ThemeColors.accentBorder
                        Behavior on color { ColorAnimation { duration: 110 } }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.label
                        Accessible.checked: selected
                        Accessible.onPressAction: segArea.clicked(null)

                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 12
                            horizontalAlignment: Text.AlignHCenter
                            text: modelData.label
                            color: selected ? ThemeColors.accentHover
                                 : (segArea.containsMouse ? ThemeColors.foreground : ThemeColors.secondaryForeground)
                            font.pixelSize: 12
                            font.weight: selected ? Font.DemiBold : Font.Medium
                            elide: Text.ElideRight
                        }

                        MouseArea {
                            id: segArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (section.followCursorEnabled !== modelData.follow) {
                                    section.followCursorEnabled = modelData.follow
                                    section.followCursorToggled(modelData.follow)
                                }
                            }
                        }
                    }
                }
            }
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
