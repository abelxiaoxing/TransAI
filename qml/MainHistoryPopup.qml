import QtQuick
import QtQuick.Controls
import "."

// Recent-translations popup (newest first). Lives in the window scene like any
// other in-window popup, so main.qml's click-outside logic treats it as inside.
Popup {
    id: popup

    signal entryActivated(var entry)
    property bool clearFailed: false
    property string searchQuery: ""
    property int selectedIndex: -1
    // Timestamp of the last close so clicking the toggle button while open
    // (which closes on press via CloseOnPressOutside) does not immediately
    // re-open the popup on release.
    property double closedAt: 0

    readonly property var filteredEntries: {
        const all = translationHistory.entries
        const q = searchQuery.trim().toLowerCase()
        if (q.length === 0) return all
        const out = []
        for (var i = 0; i < all.length; ++i) {
            const e = all[i]
            if ((e.source && e.source.toLowerCase().indexOf(q) !== -1)
                || (e.result && e.result.toLowerCase().indexOf(q) !== -1)
                || (e.targetLanguage && e.targetLanguage.toLowerCase().indexOf(q) !== -1)) {
                out.push(e)
            }
        }
        return out
    }

    function moveSelection(delta) {
        const count = filteredEntries.length
        if (count === 0) {
            selectedIndex = -1
            return
        }
        if (selectedIndex < 0) {
            selectedIndex = delta > 0 ? 0 : count - 1
        } else {
            selectedIndex = (selectedIndex + delta + count) % count
        }
        entryList.positionViewAtIndex(selectedIndex, ListView.Contain)
    }

    function activateSelected() {
        if (selectedIndex >= 0 && selectedIndex < filteredEntries.length) {
            popup.entryActivated(filteredEntries[selectedIndex])
        }
    }

    onOpened: {
        searchQuery = ""
        searchInput.text = ""
        selectedIndex = filteredEntries.length > 0 ? 0 : -1
        if (searchInput.visible) searchInput.forceActiveFocus()
        else contentColumn.forceActiveFocus()
    }

    onClosed: {
        clearFailed = false
        searchQuery = ""
        searchInput.text = ""
        selectedIndex = -1
        closedAt = Date.now()
    }

    onFilteredEntriesChanged: {
        if (filteredEntries.length === 0) selectedIndex = -1
        else if (selectedIndex >= filteredEntries.length || selectedIndex < 0) selectedIndex = 0
    }

    x: 10
    y: 44
    width: parent ? parent.width - 20 : 0
    height: Math.min(parent ? parent.height - 60 : 0, contentColumn.implicitHeight + 20)
    padding: 10
    modal: false
    dim: false
    focus: true

    background: Rectangle {
        radius: 10
        color: ThemeColors.surfaceElevated
        border.width: 1
        border.color: ThemeColors.popupBorder
    }

    contentItem: Column {
        id: contentColumn
        spacing: 8
        focus: true

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Down) {
                popup.moveSelection(1)
                event.accepted = true
            } else if (event.key === Qt.Key_Up) {
                popup.moveSelection(-1)
                event.accepted = true
            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                popup.activateSelected()
                event.accepted = true
            } else if (event.key === Qt.Key_Escape) {
                popup.close()
                event.accepted = true
            }
        }

        Item {
            width: contentColumn.width
            height: 24

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 2
                anchors.verticalCenter: parent.verticalCenter
                text: I18n.t("History")
                color: ThemeColors.foreground
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }

            Rectangle {
                id: clearChip
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: translationHistory.entries.length > 0
                height: 22
                width: clearText.implicitWidth + 14
                radius: 6
                color: clearArea.containsMouse ? ThemeColors.errorBg : "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: I18n.t("Clear")
                Accessible.onPressAction: clearArea.clicked(null)

                Text {
                    id: clearText
                    anchors.centerIn: parent
                    text: I18n.t("Clear")
                    color: clearArea.containsMouse ? ThemeColors.error : ThemeColors.mutedForeground
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: clearArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: popup.clearFailed = !translationHistory.clear()
                }
            }
        }

        TextField {
            id: searchInput
            visible: translationHistory.entries.length > 5 || text.length > 0
            width: contentColumn.width
            height: visible ? 30 : 0
            placeholderText: I18n.t("Search history...")
            placeholderTextColor: ThemeColors.subtleForeground
            color: ThemeColors.foreground
            selectionColor: Qt.alpha(ThemeColors.accent, 0.35)
            selectedTextColor: ThemeColors.foreground
            font.pixelSize: 12
            leftPadding: 10
            rightPadding: 10
            verticalAlignment: TextInput.AlignVCenter
            onTextChanged: popup.searchQuery = text

            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Down) {
                    popup.moveSelection(1)
                    event.accepted = true
                } else if (event.key === Qt.Key_Up) {
                    popup.moveSelection(-1)
                    event.accepted = true
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    popup.activateSelected()
                    event.accepted = true
                } else if (event.key === Qt.Key_Escape) {
                    if (text.length > 0) text = ""
                    else popup.close()
                    event.accepted = true
                }
            }

            background: Rectangle {
                radius: 7
                color: searchInput.activeFocus ? ThemeColors.fieldColorFocus : ThemeColors.fieldColor
                border.width: 1
                border.color: searchInput.activeFocus ? ThemeColors.borderActive : ThemeColors.border
            }
        }

        Rectangle {
            width: contentColumn.width
            height: 1
            color: ThemeColors.border
        }

        Text {
            id: clearError
            visible: popup.clearFailed
            width: contentColumn.width
            text: I18n.t("Could not clear history. Check disk space and file permissions.")
            color: ThemeColors.error
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        Text {
            visible: translationHistory.entries.length === 0
            width: contentColumn.width
            horizontalAlignment: Text.AlignHCenter
            text: I18n.t("No history yet")
            color: ThemeColors.subtleForeground
            font.pixelSize: 12
            topPadding: 20
            bottomPadding: 20
        }

        Text {
            visible: translationHistory.entries.length > 0 && popup.filteredEntries.length === 0
            width: contentColumn.width
            horizontalAlignment: Text.AlignHCenter
            text: I18n.t("No matching history")
            color: ThemeColors.subtleForeground
            font.pixelSize: 12
            topPadding: 16
            bottomPadding: 16
        }

        ListView {
            id: entryList
            visible: popup.filteredEntries.length > 0
            width: contentColumn.width
            // Reserve the header, optional search bar, separator and optional error.
            height: Math.min(contentHeight, popup.parent ? Math.max(0, popup.parent.height - 121
                        - (searchInput.visible ? searchInput.height + contentColumn.spacing : 0)
                        - (clearError.visible ? clearError.height + contentColumn.spacing : 0)) : contentHeight)
            clip: true
            spacing: 5
            boundsBehavior: Flickable.StopAtBounds
            model: popup.filteredEntries

            ScrollBar.vertical: ScrollBar {
                id: historyScrollBar
                policy: entryList.contentHeight > entryList.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                width: 6
                padding: 1
                background: Item {}
                contentItem: Rectangle {
                    implicitWidth: 4
                    radius: 2
                    color: historyScrollBar.pressed || historyScrollBar.hovered
                        ? ThemeColors.scrollbarThumbHover
                        : ThemeColors.scrollbarThumb
                }
            }

            delegate: Rectangle {
                id: entryCard
                required property int index
                required property var modelData
                readonly property bool isHighlighted: entryArea.containsMouse || copyItemArea.containsMouse
                                                      || popup.selectedIndex === index
                width: entryList.width
                height: entryColumn.implicitHeight + 16
                radius: 8
                color: isHighlighted ? ThemeColors.surfaceHover : ThemeColors.panelColor
                border.width: 1
                border.color: isHighlighted ? ThemeColors.borderStrong : ThemeColors.border
                Behavior on color { ColorAnimation { duration: 100 } }

                MouseArea {
                    id: entryArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onEntered: popup.selectedIndex = entryCard.index
                    onClicked: popup.entryActivated(entryCard.modelData)
                }

                Column {
                    id: entryColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 3

                    Item {
                        width: parent.width
                        height: Math.max(sourceText.implicitHeight, langTag.implicitHeight, 16)

                        Row {
                            anchors.left: parent.left
                            anchors.right: langTag.visible ? langTag.left : parent.right
                            anchors.rightMargin: langTag.visible ? 6 : 0
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 5

                            VectorIcon {
                                visible: entryCard.modelData.type === "screenshot"
                                width: 12
                                height: 12
                                anchors.verticalCenter: parent.verticalCenter
                                name: "image"
                                color: ThemeColors.accent
                            }

                            Text {
                                id: sourceText
                                width: entryCard.modelData.type === "screenshot" ? parent.width - 17 : parent.width
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                text: entryCard.modelData.type === "screenshot"
                                      ? (entryCard.modelData.source.length > 0
                                         ? I18n.t("[Screenshot]") + " " + entryCard.modelData.source.replace(/\s+/g, " ")
                                         : I18n.t("[Screenshot]"))
                                      : entryCard.modelData.source.replace(/\s+/g, " ")
                                color: ThemeColors.mutedForeground
                                font.pixelSize: 12
                            }
                        }

                        Text {
                            id: langTag
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            visible: text.length > 0 && !quickCopyBtn.visible
                            text: entryCard.modelData.targetLanguage || ""
                            color: ThemeColors.subtleForeground
                            font.pixelSize: 10
                            font.weight: Font.Medium
                        }
                    }

                    Text {
                        width: quickCopyBtn.visible ? parent.width - 28 : parent.width
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                        lineHeight: 1.35
                        text: entryCard.modelData.result
                        color: ThemeColors.foreground
                        font.pixelSize: 13
                    }
                }

                Rectangle {
                    id: quickCopyBtn
                    visible: entryCard.isHighlighted || itemCopyFeedback.running
                    anchors.right: parent.right
                    anchors.rightMargin: 7
                    anchors.top: parent.top
                    anchors.topMargin: 7
                    width: 24
                    height: 24
                    radius: 6
                    color: itemCopyFeedback.running ? Qt.alpha(ThemeColors.success, 0.16)
                         : copyItemArea.containsMouse ? ThemeColors.controlHover : ThemeColors.chipBg
                    border.width: 1
                    border.color: itemCopyFeedback.running ? Qt.alpha(ThemeColors.success, 0.4)
                                : copyItemArea.containsMouse ? ThemeColors.borderStrong : ThemeColors.chipBorder
                    Accessible.role: Accessible.Button
                    Accessible.name: I18n.t("Copy translation")
                    Accessible.onPressAction: copyItemArea.clicked(null)

                    VectorIcon {
                        anchors.centerIn: parent
                        width: 12
                        height: 12
                        name: itemCopyFeedback.running ? "check" : "copy"
                        color: itemCopyFeedback.running ? ThemeColors.success
                             : copyItemArea.containsMouse ? ThemeColors.foreground : ThemeColors.mutedForeground
                    }

                    MouseArea {
                        id: copyItemArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            clipboard.setText(entryCard.modelData.result)
                            itemCopyFeedback.restart()
                        }
                    }

                    Timer { id: itemCopyFeedback; interval: 1200 }
                }
            }
        }
    }
}
