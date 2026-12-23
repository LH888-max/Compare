pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: rail
    objectName: "homeSessionRail"

    required property color bgRail
    required property color bgSubtle
    required property color bgPillActive
    required property color borderHairline
    required property color textPrimary
    required property color textSecondary
    required property color textMuted
    required property color accent
    required property string iconMutedHex

    required property string sessionSearchText
    required property string selectedFolderFilter
    required property var savedFolders
    required property var filteredAutoSavedSessions
    required property var filteredSavedSessions
    required property var savedSessionTreeRows
    required property int totalAutoSavedSessionCount
    required property int totalSavedSessionCount
    required property int autoSavedSessionCount
    required property int savedSessionCount
    required property string selectedSessionGroup
    required property int selectedSessionIndex
    required property var selectedSessionEntry

    signal searchTextEdited(string text)
    signal folderFilterSelected(string folder)
    signal folderExpandedToggled(string folderPath)
    signal folderBatchOpenRequested(string folderPath)
    signal sessionSelected(string group, int index)
    signal sessionOpened(string group, int sourceIndex)
    signal openSelectedRequested()
    signal pinSessionRequested(int sourceIndex)
    signal assignFolderRequested(int sourceIndex)
    signal utilityActivated(string workflowId)

    function focusSearch() {
        sessionSearchField.forceActiveFocus()
        sessionSearchField.selectAll()
    }

    function iconUrl(name, hex) {
        return "image://themeicon/" + name + "/" + hex
    }

    Layout.fillHeight: true
    color: rail.bgRail

    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        // Borderless recessed macOS sidebar search field
        TextField {
            id: sessionSearchField
            objectName: "homeSessionSearch"
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            placeholderText: "搜索会话或路径..."
            placeholderTextColor: rail.textMuted
            color: rail.textPrimary
            font.pixelSize: 12
            text: rail.sessionSearchText
            leftPadding: 28
            rightPadding: 10
            onTextEdited: rail.searchTextEdited(text)
            Keys.onEscapePressed: event => {
                if (sessionSearchField.text.length > 0) {
                    rail.searchTextEdited("")
                    event.accepted = true
                }
            }
            Keys.onReturnPressed: event => {
                rail.openSelectedRequested()
                event.accepted = true
            }
            Keys.onEnterPressed: event => {
                rail.openSelectedRequested()
                event.accepted = true
            }
            Accessible.name: "搜索会话"
            Image {
                anchors.left: parent.left
                anchors.leftMargin: 9
                anchors.verticalCenter: parent.verticalCenter
                width: 13
                height: 13
                source: rail.iconUrl("search", rail.iconMutedHex)
                sourceSize.width: 26
                sourceSize.height: 26
                smooth: true
            }
            background: Rectangle {
                radius: 8
                color: rail.bgSubtle
                border.width: sessionSearchField.activeFocus ? 1.5 : 0
                border.color: sessionSearchField.activeFocus ? rail.accent : "transparent"
                Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
                Behavior on border.color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 6

                Label {
                    text: "自动保存"
                    color: rail.textMuted
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    Layout.topMargin: 4
                    Layout.leftMargin: 8
                }
                Label {
                    objectName: "homeAutoSavedSessionsEmpty"
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    visible: rail.autoSavedSessionCount === 0
                    text: rail.totalAutoSavedSessionCount > 0
                        ? "没有匹配的自动保存会话" : "尚无自动保存会话"
                    color: rail.textMuted
                    font.pixelSize: 11
                }
                ColumnLayout {
                    objectName: "homeAutoSavedSessionsList"
                    Layout.fillWidth: true
                    visible: rail.autoSavedSessionCount > 0
                    spacing: 2

                    Repeater {
                        model: rail.filteredAutoSavedSessions

                        delegate: Button {
                            id: autoSessionButton
                            required property int index
                            required property var modelData
                            readonly property bool selected: rail.selectedSessionGroup === "auto"
                                && rail.selectedSessionIndex === index
                            objectName: "homeAutoSavedSession_" + index
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            highlighted: selected
                            activeFocusOnTab: true
                            Accessible.name: "选择自动保存会话 " + modelData.title
                            ToolTip.visible: hovered
                            ToolTip.text: modelData.subtitle
                            onClicked: rail.sessionSelected("auto", index)
                            onDoubleClicked: rail.sessionOpened("auto", modelData.sourceIndex)
                            Keys.onPressed: event => {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                    rail.sessionSelected("auto", index)
                                    rail.sessionOpened("auto", modelData.sourceIndex)
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Space) {
                                    rail.sessionSelected("auto", index)
                                    event.accepted = true
                                }
                            }

                            background: Rectangle {
                                radius: 8
                                color: autoSessionButton.selected
                                    ? rail.bgPillActive
                                    : (autoSessionButton.hovered ? rail.bgSubtle : "transparent")
                                Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }

                                Rectangle {
                                    visible: autoSessionButton.selected
                                    anchors.left: parent.left
                                    anchors.leftMargin: 3
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: 18
                                    radius: 1.5
                                    color: rail.accent
                                }
                            }
                            contentItem: ColumnLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 8
                                anchors.topMargin: 5
                                anchors.bottomMargin: 5
                                spacing: 1
                                Label {
                                    Layout.fillWidth: true
                                    text: autoSessionButton.modelData.title
                                    color: autoSessionButton.selected ? rail.accent : rail.textPrimary
                                    font.pixelSize: 12
                                    font.weight: autoSessionButton.selected ? Font.DemiBold : Font.Medium
                                    elide: Text.ElideMiddle
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: autoSessionButton.modelData.type
                                        ? autoSessionButton.modelData.type
                                        : (autoSessionButton.modelData.subtitle || "最近会话")
                                    color: rail.textMuted
                                    font.pixelSize: 10
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    Layout.bottomMargin: 2
                    Layout.preferredHeight: 1
                    color: rail.borderHairline
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 4
                    spacing: 4
                    Label {
                        text: "保存的会话"
                        color: rail.textMuted
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }
                    Button {
                        id: pinSessionButton
                        objectName: "homeSessionPinButton"
                        visible: rail.selectedSessionGroup === "saved" && rail.selectedSessionEntry !== null
                        Layout.preferredHeight: 22
                        text: rail.selectedSessionEntry && rail.selectedSessionEntry.pinned ? "取消置顶" : "置顶"
                        font.pixelSize: 11
                        background: Rectangle {
                            radius: 6
                            color: pinSessionButton.hovered ? rail.bgPillActive : rail.bgSubtle
                            Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                        }
                        contentItem: Label {
                            text: pinSessionButton.text
                            color: rail.textPrimary
                            font.pixelSize: 11
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 8
                            rightPadding: 8
                        }
                        onClicked: {
                            if (rail.selectedSessionEntry) {
                                rail.pinSessionRequested(rail.selectedSessionEntry.sourceIndex)
                            }
                        }
                    }
                    Button {
                        id: folderAssignButton
                        objectName: "homeSessionFolderButton"
                        visible: rail.selectedSessionGroup === "saved" && rail.selectedSessionEntry !== null
                        Layout.preferredHeight: 22
                        text: "分组"
                        font.pixelSize: 11
                        background: Rectangle {
                            radius: 6
                            color: folderAssignButton.hovered ? rail.bgPillActive : rail.bgSubtle
                            Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                        }
                        contentItem: Label {
                            text: folderAssignButton.text
                            color: rail.textPrimary
                            font.pixelSize: 11
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 8
                            rightPadding: 8
                        }
                        onClicked: {
                            if (rail.selectedSessionEntry) {
                                rail.assignFolderRequested(rail.selectedSessionEntry.sourceIndex)
                            }
                        }
                    }
                }
                Flow {
                    objectName: "homeSessionFolderFilterBar"
                    Layout.fillWidth: true
                    Layout.leftMargin: 6
                    Layout.rightMargin: 4
                    spacing: 4
                    visible: rail.savedFolders.length > 1
                    Button {
                        id: allFoldersPill
                        height: 22
                        text: "全部"
                        font.pixelSize: 11
                        checkable: true
                        checked: rail.selectedFolderFilter.length === 0
                        background: Rectangle {
                            radius: 6
                            color: allFoldersPill.checked
                                ? rail.bgPillActive
                                : (allFoldersPill.hovered ? rail.bgSubtle : "transparent")
                            Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                        }
                        contentItem: Label {
                            text: allFoldersPill.text
                            color: allFoldersPill.checked ? rail.accent : rail.textSecondary
                            font.pixelSize: 11
                            font.weight: allFoldersPill.checked ? Font.DemiBold : Font.Normal
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 8
                            rightPadding: 8
                        }
                        onClicked: rail.folderFilterSelected("")
                    }
                    Repeater {
                        model: rail.savedFolders
                        delegate: Button {
                            id: folderFilterPill
                            required property string modelData
                            height: 22
                            text: modelData
                            font.pixelSize: 11
                            checkable: true
                            checked: rail.selectedFolderFilter === modelData
                            background: Rectangle {
                                radius: 6
                                color: folderFilterPill.checked
                                    ? rail.bgPillActive
                                    : (folderFilterPill.hovered ? rail.bgSubtle : "transparent")
                                Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                            }
                            contentItem: Label {
                                text: folderFilterPill.text
                                color: folderFilterPill.checked ? rail.accent : rail.textSecondary
                                font.pixelSize: 11
                                font.weight: folderFilterPill.checked ? Font.DemiBold : Font.Normal
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                leftPadding: 8
                                rightPadding: 8
                            }
                            onClicked: rail.folderFilterSelected(modelData)
                        }
                    }
                }
                Label {
                    objectName: "homeSavedSessionsEmpty"
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    visible: rail.savedSessionCount === 0
                    text: rail.totalSavedSessionCount > 0
                        ? "没有匹配的保存会话" : "尚无保存的会话"
                    color: rail.textMuted
                    font.pixelSize: 11
                }
                ColumnLayout {
                    objectName: "homeSavedSessionsList"
                    Layout.fillWidth: true
                    visible: rail.savedSessionCount > 0
                    spacing: 2

                    Repeater {
                        model: rail.savedSessionTreeRows

                        delegate: Item {
                            id: treeRowDelegate
                            required property var modelData
                            readonly property string rowKind: modelData.kind
                            Layout.fillWidth: true
                            Layout.preferredHeight: rowKind === "section" ? 22 : (rowKind === "folder" ? 26 : 44)

                            Label {
                                visible: treeRowDelegate.rowKind === "section"
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                text: treeRowDelegate.rowKind === "section"
                                    ? (treeRowDelegate.modelData.label + " (" + treeRowDelegate.modelData.count + ")")
                                    : ""
                                color: rail.accent
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                verticalAlignment: Text.AlignVCenter
                            }

                            RowLayout {
                                visible: treeRowDelegate.rowKind === "folder"
                                anchors.fill: parent
                                anchors.leftMargin: treeRowDelegate.modelData.depth * 12
                                spacing: 2

                                Button {
                                    id: folderToggleBtn
                                    objectName: treeRowDelegate.rowKind === "folder"
                                        ? ("homeSessionFolderNode_" + treeRowDelegate.modelData.path) : ""
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    onClicked: rail.folderExpandedToggled(treeRowDelegate.modelData.path)
                                    background: Rectangle {
                                        radius: 6
                                        color: folderToggleBtn.hovered ? rail.bgSubtle : "transparent"
                                        Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                                    }
                                    contentItem: RowLayout {
                                        spacing: 4
                                        Image {
                                            Layout.leftMargin: 6
                                            Layout.preferredWidth: 11
                                            Layout.preferredHeight: 11
                                            source: rail.iconUrl(
                                                treeRowDelegate.rowKind === "folder" && treeRowDelegate.modelData.expanded
                                                    ? "chevrondown" : "chevronright",
                                                rail.iconMutedHex)
                                            sourceSize.width: 22
                                            sourceSize.height: 22
                                            smooth: true
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: treeRowDelegate.rowKind === "folder"
                                                ? (treeRowDelegate.modelData.name
                                                   + " (" + treeRowDelegate.modelData.count + ")")
                                                : ""
                                            color: rail.textSecondary
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }
                                }

                                Button {
                                    id: folderBatchOpenBtn
                                    objectName: treeRowDelegate.rowKind === "folder"
                                        ? ("homeSessionFolderOpen_" + treeRowDelegate.modelData.path) : ""
                                    Layout.preferredHeight: 22
                                    text: "打开"
                                    ToolTip.visible: hovered
                                    ToolTip.text: "批量打开此分组（含子分组）下的全部会话"
                                    onClicked: rail.folderBatchOpenRequested(treeRowDelegate.modelData.path)
                                    background: Rectangle {
                                        radius: 6
                                        color: folderBatchOpenBtn.hovered ? rail.bgPillActive : rail.bgSubtle
                                        Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                                    }
                                    contentItem: Label {
                                        text: folderBatchOpenBtn.text
                                        color: rail.textSecondary
                                        font.pixelSize: 11
                                        leftPadding: 6
                                        rightPadding: 6
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }

                            Button {
                                id: savedSessionButton
                                visible: treeRowDelegate.rowKind === "session"
                                readonly property var entry: treeRowDelegate.rowKind === "session"
                                    ? treeRowDelegate.modelData.entry : ({})
                                readonly property int flatIndex: treeRowDelegate.rowKind === "session"
                                    ? treeRowDelegate.modelData.flatIndex : -1
                                readonly property bool selected: rail.selectedSessionGroup === "saved"
                                    && rail.selectedSessionEntry !== null
                                    && entry.sourceIndex === rail.selectedSessionEntry.sourceIndex
                                objectName: treeRowDelegate.rowKind === "session"
                                    ? ("homeSavedSession_" + flatIndex) : ""
                                anchors.fill: parent
                                anchors.leftMargin: treeRowDelegate.modelData.depth * 12
                                highlighted: selected
                                enabled: true
                                activeFocusOnTab: true
                                Accessible.name: treeRowDelegate.rowKind === "session"
                                    ? ("选择保存的会话 " + entry.title) : ""
                                ToolTip.visible: hovered
                                ToolTip.text: treeRowDelegate.rowKind === "session"
                                    ? (entry.folder ? (entry.folder + " · " + entry.path) : entry.path) : ""
                                onClicked: {
                                    const idx = rail.filteredSavedSessions.indexOf(entry)
                                    rail.sessionSelected("saved", idx >= 0 ? idx : 0)
                                }
                                onDoubleClicked: {
                                    if (entry.available)
                                        rail.sessionOpened("saved", entry.sourceIndex)
                                }
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                        const idx = rail.filteredSavedSessions.indexOf(entry)
                                        rail.sessionSelected("saved", idx >= 0 ? idx : 0)
                                        if (entry.available)
                                            rail.sessionOpened("saved", entry.sourceIndex)
                                        event.accepted = true
                                    } else if (event.key === Qt.Key_Space) {
                                        const idx = rail.filteredSavedSessions.indexOf(entry)
                                        rail.sessionSelected("saved", idx >= 0 ? idx : 0)
                                        event.accepted = true
                                    }
                                }

                                background: Rectangle {
                                    radius: 8
                                    color: savedSessionButton.selected
                                        ? rail.bgPillActive
                                        : (savedSessionButton.hovered ? rail.bgSubtle : "transparent")
                                    Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }

                                    Rectangle {
                                        visible: savedSessionButton.selected
                                        anchors.left: parent.left
                                        anchors.leftMargin: 3
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 3
                                        height: 18
                                        radius: 1.5
                                        color: rail.accent
                                    }
                                }
                                contentItem: ColumnLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 8
                                    anchors.topMargin: 5
                                    anchors.bottomMargin: 5
                                    spacing: 1
                                    Label {
                                        Layout.fillWidth: true
                                        text: treeRowDelegate.rowKind === "session"
                                            ? ((savedSessionButton.entry.pinned ? "★ " : "")
                                               + (savedSessionButton.entry.locked ? "[锁定] " : "")
                                               + savedSessionButton.entry.title)
                                            : ""
                                        color: !savedSessionButton.enabled
                                            ? rail.textMuted
                                            : (savedSessionButton.selected ? rail.accent : rail.textPrimary)
                                        font.pixelSize: 12
                                        font.weight: savedSessionButton.selected ? Font.DemiBold : Font.Medium
                                        elide: Text.ElideMiddle
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: treeRowDelegate.rowKind === "session"
                                            ? (savedSessionButton.entry.type || "保存的会话")
                                            : ""
                                        color: rail.textMuted
                                        font.pixelSize: 10
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: rail.borderHairline
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 2

            Repeater {
                model: [
                    { id: "settings", icon: "settings", text: "设置" },
                    { id: "help", icon: "help", text: "帮助" },
                    { id: "about", icon: "info", text: "关于" }
                ]

                delegate: Button {
                    id: railFooterBtn
                    required property var modelData
                    objectName: "nav_" + modelData.id
                    Layout.fillWidth: true
                    Layout.preferredHeight: 28
                    activeFocusOnTab: true
                    Accessible.name: modelData.text
                    onClicked: rail.utilityActivated(modelData.id)

                    background: Rectangle {
                        radius: 6
                        color: railFooterBtn.down
                            ? rail.bgPillActive
                            : (railFooterBtn.hovered ? rail.bgSubtle : "transparent")
                        Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                    }
                    contentItem: RowLayout {
                        spacing: 4
                        Item { Layout.fillWidth: true }
                        Image {
                            Layout.preferredWidth: 13
                            Layout.preferredHeight: 13
                            source: rail.iconUrl(railFooterBtn.modelData.icon, rail.iconMutedHex)
                            sourceSize.width: 26
                            sourceSize.height: 26
                            smooth: true
                        }
                        Label {
                            text: railFooterBtn.modelData.text
                            color: rail.textSecondary
                            font.pixelSize: 11
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }
        }
    }

    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 1
        color: rail.borderHairline
    }
}
