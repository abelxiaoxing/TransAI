import QtQuick
import QtQuick.Controls

Flickable {
    id: flick

    property bool autoScroll: false
    property alias text: textedit.text
    property alias readOnly: textedit.readOnly
    property alias textedit: textedit
    property alias wrapMode: textedit.wrapMode

    property int fontPixelSize: 15
    property color textColor: ThemeColors.foreground
    property int horizontalPadding: 16
    property int verticalPadding: 12
    property int rightExtraPadding: 0
    property string placeholderText: ""
    signal copyWithoutSelection()
    signal imagePasted(var image)

    readonly property real contentImplicitHeight: textedit.implicitHeight
    readonly property int lineCount: textedit.lineCount
    readonly property bool canScrollUp: contentY > 2
    readonly property bool canScrollDown: contentHeight - height - contentY > 2
    property real _lastContentHeight: 0

    contentWidth: width
    // Keep the Flickable content area at least as tall as the viewport so clicks
    // in empty lower space still focus the editor instead of falling through.
    contentHeight: Math.max(textedit.height, height)
    flickableDirection: Flickable.VerticalFlick
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    function scrollToBottom() {
        if (flick.contentHeight - flick.height >= 0) {
            flick.contentY = flick.contentHeight - flick.height
        }
    }

    ScrollBar.vertical: ScrollBar {
        id: scrollbar
        policy: flick.contentHeight > flick.height + 1 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
        width: 8
        padding: 2
        background: Item {}
        contentItem: Rectangle {
            implicitWidth: 4
            radius: 2
            color: scrollbar.pressed || scrollbar.hovered
                ? ThemeColors.scrollbarThumbHover
                : ThemeColors.scrollbarThumb
            opacity: scrollbar.active || scrollbar.hovered ? 1.0 : 0.45
            Behavior on opacity { NumberAnimation { duration: 150 } }
            Behavior on color { ColorAnimation { duration: 120 } }
        }
    }

    // Sticky auto-scroll: only follow streaming growth while the user is
    // already near the bottom; scrolling up to read earlier lines stays put.
    onContentHeightChanged: {
        const wasNearBottom = _lastContentHeight <= height + 2
                              || (_lastContentHeight - height - contentY) <= 28
        _lastContentHeight = contentHeight
        if (autoScroll && wasNearBottom) {
            flick.scrollToBottom()
        }
    }

    Text {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: flick.horizontalPadding
        anchors.rightMargin: flick.horizontalPadding + flick.rightExtraPadding
        anchors.topMargin: flick.verticalPadding
        visible: flick.placeholderText.length > 0 && textedit.text.length === 0
        text: flick.placeholderText
        color: ThemeColors.subtleForeground
        font.pixelSize: flick.fontPixelSize
        wrapMode: Text.WordWrap
    }

    TextEdit {
        id: textedit
        leftPadding: flick.horizontalPadding
        rightPadding: flick.horizontalPadding + flick.rightExtraPadding
        topPadding: flick.verticalPadding
        bottomPadding: flick.verticalPadding
        wrapMode: TextEdit.Wrap
        textFormat: TextEdit.PlainText
        // TextEdit claims the native Copy/Paste shortcuts, so handle both
        // no-selection copy and clipboard-image paste here.
        Keys.onPressed: event => {
            if (!selectedText && event.matches(StandardKey.Copy)) {
                flick.copyWithoutSelection()
                event.accepted = true
                return
            }
            if (!readOnly && event.matches(StandardKey.Paste)
                && typeof clipboard !== "undefined"
                && typeof clipboard.hasImage === "function"
                && clipboard.hasImage()) {
                flick.imagePasted(clipboard.image())
                event.accepted = true
            }
        }
        width: flick.width
        height: Math.max(implicitHeight, flick.height)
        font.pixelSize: flick.fontPixelSize
        font.letterSpacing: 0.15
        selectByMouse: true
        selectByKeyboard: true
        color: flick.textColor
        selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
        selectedTextColor: ThemeColors.foreground
    }
}
