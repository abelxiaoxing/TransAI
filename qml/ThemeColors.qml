pragma Singleton
import QtQml
import QtQuick

QtObject {
    // Obsidian glass. Keep the reading surface dark even on a white desktop.
    readonly property color background: "#0C111C"
    readonly property color gradientTop: "#192339"
    readonly property color gradientBottom: "#111320"
    readonly property color toolbarTint: "#082E4B79"
    readonly property color iceTint: "#116AC9FF"
    readonly property color violetTint: "#109E84FF"
    readonly property color iceLight: "#4464CAFF"
    readonly property color violetLight: "#4E9380FF"
    readonly property color glassTop: "#20E3F2FF"
    readonly property color glassBottom: "#0AADC6FF"
    readonly property color glassGlint: "#8BDBF4FF"
    readonly property color wellTop: "#71040A16"
    readonly property color wellBottom: "#30172132"
    readonly property color panelColor: "#222D40"
    readonly property color fieldColor: "#65040B18"
    readonly property color fieldColorFocus: "#9B111F38"
    readonly property color surfaceElevated: "#FA1C2639"
    readonly property color surfaceHover: "#30405A"
    readonly property color surfacePressed: "#364863"
    readonly property color rowHighlightColor: "#30435D"

    // Typography hierarchy
    readonly property color foreground: "#F1F3F7"
    readonly property color secondaryForeground: "#D4DEEE"
    readonly property color mutedForeground: "#A4B5CB"
    readonly property color subtleForeground: "#879AB3"

    // Accents (restrained cool blue, kept to <5% surface area)
    readonly property color accent: "#81CCFF"
    readonly property color accentHover: "#B6E5FF"
    readonly property color accentSoft: Qt.alpha(accent, 0.15)
    readonly property color accentBorder: Qt.alpha(accent, 0.44)
    readonly property color accentPurple: "#9B87F5"

    // Borders & hairlines
    readonly property color border: Qt.rgba(1, 1, 1, 0.08)
    readonly property color borderStrong: Qt.rgba(1, 1, 1, 0.13)
    readonly property color borderActive: Qt.rgba(0.369, 0.608, 1.0, 0.62)
    readonly property color borderIdle: Qt.rgba(1, 1, 1, 0.07)
    readonly property color hairline: Qt.rgba(1, 1, 1, 0.05)

    // Foreground on accent-filled surfaces
    readonly property color accentForeground: "#0B0E14"
    readonly property color accentForegroundDisabled: "#687082"

    // Chips & subtle controls
    readonly property color chipBg: Qt.rgba(1, 1, 1, 0.045)
    readonly property color chipBorder: Qt.rgba(1, 1, 1, 0.08)
    readonly property color controlIdle: "transparent"
    readonly property color controlHover: Qt.rgba(1, 1, 1, 0.075)
    readonly property color controlDown: Qt.rgba(1, 1, 1, 0.12)

    // Popups, tooltips & scrollbars
    readonly property color popupBorder: Qt.rgba(1, 1, 1, 0.12)
    readonly property color popupSelectedText: "#0B0E14"
    readonly property color tooltipBg: "#202530"
    readonly property color tooltipBorder: Qt.rgba(1, 1, 1, 0.14)
    readonly property color scrollbarThumb: Qt.rgba(1, 1, 1, 0.16)
    readonly property color scrollbarThumbHover: Qt.rgba(1, 1, 1, 0.30)

    // Semantic
    readonly property color success: "#4CC38A"
    readonly property color error: "#F06A6A"
    readonly property color errorBg: Qt.rgba(0.941, 0.416, 0.416, 0.10)
    readonly property color errorBorder: Qt.rgba(0.941, 0.416, 0.416, 0.28)
    readonly property color infoBg: Qt.rgba(0.369, 0.608, 1.0, 0.11)
    readonly property color warningBg: Qt.rgba(0.898, 0.663, 0.298, 0.11)
    readonly property color warningBorder: Qt.rgba(0.898, 0.663, 0.298, 0.28)
    readonly property color infoText: "#7FB2FF"
    readonly property color warningText: "#E5A94C"
}
