import QtQuick

// Shared page canvas: clean neutral graphite with an imperceptible top
// luminance falloff. No decorative blobs or hard-edged shapes.
Item {
    id: root

    // Retained for caller compatibility.
    property int accentCircleTopMargin: 0
    // Matches the outer window frame radius on transparent compositors
    // (Wayland / macOS) so corners never bleed outside the rounded border.
    property real cornerRadius: 0

    anchors.fill: parent

    Rectangle {
        anchors.fill: parent
        radius: root.cornerRadius
        color: ThemeColors.background
        gradient: Gradient {
            GradientStop { position: 0.0; color: ThemeColors.gradientTop }
            GradientStop { position: 0.35; color: ThemeColors.background }
            GradientStop { position: 1.0; color: ThemeColors.gradientBottom }
        }
    }
}
