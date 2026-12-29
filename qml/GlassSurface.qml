import QtQuick

// A tinted body, a fine rim and an asymmetric strip of reflected light.
// Works on the software scene graph too; no live texture grabs or shaders.
Rectangle {
    id: glass
    property bool inset: false
    property bool highlighted: false
    radius: 15
    border.width: 1
    border.color: highlighted ? ThemeColors.accentBorder : ThemeColors.borderStrong
    Behavior on border.color { ColorAnimation { duration: 110 } }
    gradient: Gradient {
        GradientStop { position: 0; color: glass.inset ? ThemeColors.wellTop : ThemeColors.glassTop }
        GradientStop { position: 1; color: glass.inset ? ThemeColors.wellBottom : ThemeColors.glassBottom }
    }
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: parent.radius
        anchors.rightMargin: parent.radius
        height: 1
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: 0.18; color: ThemeColors.glassGlint }
            GradientStop { position: 0.72; color: ThemeColors.hairline }
            GradientStop { position: 1; color: "transparent" }
        }
    }
}
