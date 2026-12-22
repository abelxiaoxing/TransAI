pragma Singleton
import QtQml
import QtQuick

QtObject {
    // Single source of truth for the app-wide neutral graphite dark palette
    // (Linear / Raycast inspired). Registered as a singleton in qmldir.

    // Surface hierarchy (Surface 0 → Surface 3)
    readonly property color background: "#111317"
    readonly property color panelColor: "#161920"
    readonly property color panelColorAlt: "#111317"
    readonly property color fieldColor: "#13161C"
    readonly property color fieldColorFocus: "#1A1F29"
    readonly property color surfaceElevated: "#1C2029"
    readonly property color surfaceHover: "#222733"
    readonly property color surfacePressed: "#2A3040"
    readonly property color rowHighlightColor: "#242A38"
    readonly property color cardColor: "#161920"
    readonly property color gradientTop: "#14171E"
    readonly property color gradientBottom: "#0F1115"

    // Typography hierarchy
    readonly property color foreground: "#F1F3F7"
    readonly property color secondaryForeground: "#C8CDD8"
    readonly property color mutedForeground: "#8F97A7"
    readonly property color subtleForeground: "#5B6374"

    // Accents (restrained cool blue, kept to <5% surface area)
    readonly property color accent: "#5E9BFF"
    readonly property color accentHover: "#7CB0FF"
    readonly property color accentSoft: Qt.rgba(0.369, 0.608, 1.0, 0.14)
    readonly property color accentBorder: Qt.rgba(0.369, 0.608, 1.0, 0.42)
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
