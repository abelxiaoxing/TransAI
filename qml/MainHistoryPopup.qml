import QtQuick
import QtQuick.Controls
import "."

// Recent-translations popup (newest first). Lives in the window scene like any
// other in-window popup, so main.qml's click-outside logic treats it as inside.
Popup {
    id: popup

    signal entryActivated(var entry)
    property bool clearFailed: false
    property bool confirmingClear: false
    property string searchQuery: ""
    property int selectedIndex: -1
    property int copiedSourceIndex: -1
    // Timestamp of the last close so clicking the toggle button while open
    // (which closes on press via CloseOnPressOutside) does not immediately
    // re-open the popup on release.
    property double closedAt: 0

    function formatRelativeTime(isoString) {
        if (!isoString) return ""
        const parsed = Date.parse(isoString)
        if (isNaN(parsed)) return ""
        const diffSec = Math.max(0, Math.floor((Date.now() - parsed) / 1000))
        if (diffSec < 60) return I18n.t("Just now")
        const diffMin = Math.floor(diffSec / 60)
        if (diffMin < 60) return I18n.t("%1m ago", diffMin)
        const diffHour = Math.floor(diffMin / 60)
        if (diffHour < 24) return I18n.t("%1h ago", diffHour)
        const diffDay = Math.floor(diffHour / 24)
        if (diffDay === 1) return I18n.t("Yesterday")
        if (diffDay < 7) return I18n.t("%1d ago", diffDay)
        const d = new Date(parsed)
        const mm = String(d.getMonth() + 1).padStart(2, "0")
        const dd = String(d.getDate()).padStart(2, "0")
        return mm + "-" + dd
    }

    function removeFilteredAt(filteredIdx) {
        if (filteredIdx >= 0 && filteredIdx < filteredSourceIndices.length) {
            copiedSourceIndex = -1
            translationHistory.removeAt(filteredSourceIndices[filteredIdx])
        }
    }

    function removeSelected() {
        removeFilteredAt(selectedIndex)
    }

    function copySelected() {
        if (selectedIndex < 0 || selectedIndex >= filteredEntries.length) {
            return
        }
        const entry = filteredEntries[selectedIndex]
        if (!entry || !entry.result) {
            return
        }
        clipboard.setText(entry.result)
        copiedSourceIndex = filteredSourceIndices[selectedIndex]
        copiedFeedbackTimer.restart()
    }

    Timer {
        id: copiedFeedbackTimer
        interval: 1200
        onTriggered: popup.copiedSourceIndex = -1
    }

    Timer {
        id: clearConfirmResetTimer
        interval: 3000
        onTriggered: popup.confirmingClear = false
    }

    readonly property var _filtered: {
        const all = translationHistory.entries
        const q = searchQuery.trim().toLowerCase()
        const entries = []
        const indices = []
        for (var i = 0; i < all.length; ++i) {
            const e = all[i]
            if (q.length === 0
                || (e.source && e.source.toLowerCase().indexOf(q) !== -1)
                || (e.result && e.result.toLowerCase().indexOf(q) !== -1)
                || (e.targetLanguage && e.targetLanguage.toLowerCase().indexOf(q) !== -1)
                || (e.provider && e.provider.toLowerCase().indexOf(q) !== -1)
                || (e.model && e.model.toLowerCase().indexOf(q) !== -1)) {
                entries.push(e)
                indices.push(i)
            }
        }
        return { entries: entries, indices: indices }
    }
    readonly property var filteredEntries: _filtered.entries
    readonly property var filteredSourceIndices: _filtered.indices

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
        confirmingClear = false
        clearConfirmResetTimer.stop()
        copiedFeedbackTimer.stop()
        copiedSourceIndex = -1
        searchQuery = ""
        searchInput.text = ""
        selectedIndex = -1
        closedAt = Date.now()
    }

    onFilteredEntriesChanged: {
        if (filteredEntries.length === 0) selectedIndex = -1
        else if (selectedIndex < 0) selectedIndex = 0
        else if (selectedIndex >= filteredEntries.length) selectedIndex = filteredEntries.length - 1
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
            } else if (event.matches(StandardKey.Copy)) {
                popup.copySelected()
                event.accepted = true
            } else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
                popup.removeSelected()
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
                color: popup.confirmingClear || clearArea.containsMouse ? ThemeColors.errorBg : "transparent"
                border.width: popup.confirmingClear ? 1 : 0
                border.color: ThemeColors.errorBorder
                Accessible.role: Accessible.Button
                Accessible.name: popup.confirmingClear ? I18n.t("Confirm clear?") : I18n.t("Clear")
                Accessible.onPressAction: clearArea.clicked(null)

                Text {
                    id: clearText
                    anchors.centerIn: parent
                    text: popup.confirmingClear ? I18n.t("Confirm clear?") : I18n.t("Clear")
                    color: popup.confirmingClear || clearArea.containsMouse ? ThemeColors.error : ThemeColors.mutedForeground
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: clearArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (!popup.confirmingClear) {
                            popup.confirmingClear = true
                            clearConfirmResetTimer.restart()
                            return
                        }
                        clearConfirmResetTimer.stop()
                        popup.confirmingClear = false
                        popup.clearFailed = !translationHistory.clear()
                    }
                }
            }
        }

        TextField {
            id: searchInput
            visible: translationHistory.entries.length > 0 || text.length > 0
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
                } else if (event.matches(StandardKey.Copy) && selectedText.length === 0) {
                    popup.copySelected()
                    event.accepted = true
                } else if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) {
                    // Never delete a history entry while the user is editing an IME composition.
                    if (preeditText.length > 0) {
                        return
                    }
                    if (text.length === 0) {
                        popup.removeSelected()
                        event.accepted = true
                    } else if ((event.key === Qt.Key_Backspace && cursorPosition === 0 && selectedText.length === 0)
                               || (event.key === Qt.Key_Delete && cursorPosition === text.length && selectedText.length === 0)) {
                        event.accepted = true
                    }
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
                                                      || deleteItemArea.containsMouse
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
                            anchors.right: metaTags.visible ? metaTags.left : parent.right
                            anchors.rightMargin: metaTags.visible ? 6 : 0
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

                        Row {
                            id: metaTags
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            visible: !itemActionsRow.visible
                            spacing: 6

                            Text {
                                id: timeTag
                                visible: text.length > 0
                                text: popup.formatRelativeTime(entryCard.modelData.timestamp)
                                color: ThemeColors.subtleForeground
                                font.pixelSize: 10
                            }

                            Text {
                                id: langTag
                                visible: text.length > 0
                                text: entryCard.modelData.targetLanguage || ""
                                color: ThemeColors.subtleForeground
                                font.pixelSize: 10
                                font.weight: Font.Medium
                            }
                        }
                    }

                    Text {
                        width: itemActionsRow.visible ? parent.width - 56 : parent.width
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                        lineHeight: 1.35
                        text: entryCard.modelData.result
                        color: ThemeColors.foreground
                        font.pixelSize: 13
                    }
                }

                Row {
                    id: itemActionsRow
                    readonly property bool copied: itemCopyFeedback.running
                                                   || (popup.copiedSourceIndex >= 0
                                                       && popup.copiedSourceIndex === popup.filteredSourceIndices[entryCard.index])
                    visible: entryCard.isHighlighted || copied
                    anchors.right: parent.right
                    anchors.rightMargin: 7
                    anchors.top: parent.top
                    anchors.topMargin: 7
                    spacing: 4

                    Rectangle {
                        id: quickCopyBtn
                        width: 24
                        height: 24
                        radius: 6
                        color: itemActionsRow.copied ? Qt.alpha(ThemeColors.success, 0.16)
                             : copyItemArea.containsMouse ? ThemeColors.controlHover : ThemeColors.chipBg
                        border.width: 1
                        border.color: itemActionsRow.copied ? Qt.alpha(ThemeColors.success, 0.4)
                                    : copyItemArea.containsMouse ? ThemeColors.borderStrong : ThemeColors.chipBorder
                        Accessible.role: Accessible.Button
                        Accessible.name: I18n.t("Copy translation")
                        Accessible.onPressAction: copyItemArea.clicked(null)

                        VectorIcon {
                            anchors.centerIn: parent
                            width: 12
                            height: 12
                            name: itemActionsRow.copied ? "check" : "copy"
                            color: itemActionsRow.copied ? ThemeColors.success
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

                    Rectangle {
                        id: deleteItemBtn
                        width: 24
                        height: 24
                        radius: 6
                        color: deleteItemArea.containsMouse ? ThemeColors.errorBg : ThemeColors.chipBg
                        border.width: 1
                        border.color: deleteItemArea.containsMouse ? ThemeColors.errorBorder : ThemeColors.chipBorder
                        Accessible.role: Accessible.Button
                        Accessible.name: I18n.t("Delete entry")
                        Accessible.onPressAction: deleteItemArea.clicked(null)

                        VectorIcon {
                            anchors.centerIn: parent
                            width: 12
                            height: 12
                            name: "trash"
                            color: deleteItemArea.containsMouse ? ThemeColors.error : ThemeColors.mutedForeground
                        }

                        MouseArea {
                            id: deleteItemArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: popup.removeFilteredAt(entryCard.index)
                        }
                    }
                }
            }
        }
    }
}
