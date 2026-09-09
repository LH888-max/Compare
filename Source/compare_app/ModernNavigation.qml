pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "modernNavigationRoot"
    color: "#f4f7fa"
    readonly property int workflowCount: workflows.length
    readonly property string workflowIds: "binary,folder,text,merge,image,archive,table,executable,media,registry"
    // qmllint disable unqualified
    readonly property var savedSessions: workspace ? workspace.savedSessionEntries : []
    readonly property var autoSavedSessions: workspace ? workspace.autoSavedSessionEntries : []
    // qmllint enable unqualified
    property string sessionSearchText: ""
    readonly property var filteredSavedSessions: savedSessions.filter(
        entry => root.sessionMatches(entry))
    readonly property var filteredAutoSavedSessions: autoSavedSessions.filter(
        entry => root.sessionMatches(entry))
    readonly property int totalSavedSessionCount: savedSessions.length
    readonly property int totalAutoSavedSessionCount: autoSavedSessions.length
    readonly property int savedSessionCount: filteredSavedSessions.length
    readonly property int autoSavedSessionCount: filteredAutoSavedSessions.length
    property string selectedSessionGroup: autoSavedSessionCount > 0
        ? "auto" : (savedSessionCount > 0 ? "saved" : "")
    property int selectedSessionIndex: 0
    readonly property var selectedSessionEntry: selectedSessionGroup === "auto"
        && selectedSessionIndex >= 0 && selectedSessionIndex < autoSavedSessionCount
        ? filteredAutoSavedSessions[selectedSessionIndex]
        : (selectedSessionGroup === "saved"
           && selectedSessionIndex >= 0 && selectedSessionIndex < savedSessionCount
           ? filteredSavedSessions[selectedSessionIndex] : null)
    readonly property bool hasSelectedSession: selectedSessionEntry !== null
    onSessionSearchTextChanged: {
        selectedSessionGroup = autoSavedSessionCount > 0
            ? "auto" : (savedSessionCount > 0 ? "saved" : "")
        selectedSessionIndex = 0
    }
    // qmllint disable unqualified
    readonly property string versionText: applicationVersion + " · 会话主页"
    // qmllint enable unqualified
    signal workflowActivated(string workflowId)

    function activateWorkflow(workflowId) {
        workflowActivated(workflowId)
        // qmllint disable unqualified
        workspace.launchWorkflow(workflowId)
        // qmllint enable unqualified
    }

    function openDroppedUrls(urls) {
        // qmllint disable unqualified
        workspace.openDroppedUrls(urls)
        // qmllint enable unqualified
    }

    function openHomeSession(group, index) {
        // qmllint disable unqualified
        workspace.openHomeSession(group, index)
        // qmllint enable unqualified
    }

    function editHomeSession(group, index) {
        // qmllint disable unqualified
        workspace.editHomeSession(group, index)
        // qmllint enable unqualified
    }

    function renameHomeSession(index, title) {
        // qmllint disable unqualified
        workspace.renameHomeSession(index, title)
        // qmllint enable unqualified
    }

    function removeHomeSession(index) {
        // qmllint disable unqualified
        workspace.removeHomeSession(index)
        // qmllint enable unqualified
    }

    function setHomeSessionLocked(index, locked) {
        // qmllint disable unqualified
        workspace.setHomeSessionLocked(index, locked)
        // qmllint enable unqualified
    }

    function sessionMatches(entry) {
        const needle = sessionSearchText.trim().toLocaleLowerCase()
        if (needle.length === 0)
            return true
        const haystack = (entry.title + " " + entry.type + " "
                          + entry.leftPath + " " + entry.rightPath)
            .toLocaleLowerCase()
        return haystack.indexOf(needle) >= 0
    }

    function selectHomeSession(group, index) {
        selectedSessionGroup = group
        selectedSessionIndex = index
    }

    readonly property var workflows: [
        { id: "binary", title: "二进制比较", description: "实时查看左右文件的十六进制内容与差异", glyph: "01", accent: "#0284c7" },
        { id: "folder", title: "文件夹比较", description: "递归比较目录结构、大小、时间和文件内容", glyph: "DIR", accent: "#16a34a" },
        { id: "text", title: "文本比较", description: "逐行查看文本差异并跳转到对应位置", glyph: "TXT", accent: "#7c3aed" },
        { id: "merge", title: "三方文本合并", description: "根据基准文件合并左右修改并处理冲突", glyph: "3W", accent: "#9333ea" },
        { id: "image", title: "图像比较", description: "并排查看原图、像素变化和差异图", glyph: "IMG", accent: "#db2777" },
        { id: "archive", title: "ZIP / ZIP64", description: "比较压缩包目录、大小、CRC 和时间", glyph: "ZIP", accent: "#d97706" },
        { id: "table", title: "CSV / TSV 表格", description: "按关键列匹配记录并突出字段差异", glyph: "TAB", accent: "#0891b2" },
        { id: "executable", title: "EXE / DLL 信息", description: "比较 Windows PE 版本、架构和元数据", glyph: "PE", accent: "#475569" },
        { id: "media", title: "媒体标签", description: "比较音视频编码、尺寸、时长和标签", glyph: "TAG", accent: "#e11d48" },
        { id: "registry", title: "注册表导出", description: "比较两个 .reg 文件的键、值和数据", glyph: "REG", accent: "#4f46e5" }
    ]

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            spacing: 10

            Image {
                objectName: "brandIcon"
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                source: "qrc:/app/app_icon_1024.png"
                sourceSize.width: 88
                sourceSize.height: 88
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
            }

            ColumnLayout {
                spacing: 0
                Label {
                    text: "Compare"
                    color: "#0f172a"
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Label {
                    text: root.versionText
                    color: "#64748b"
                    font.pixelSize: 10
                }
            }

            Item { Layout.fillWidth: true }

            Button {
                id: helpButton
                objectName: "nav_help"
                text: "使用帮助"
                onClicked: root.activateWorkflow("help")
            }
            Button {
                id: settingsButton
                objectName: "nav_settings"
                text: "设置"
                onClicked: root.activateWorkflow("settings")
            }
            Button {
                id: aboutButton
                objectName: "nav_about"
                text: "软件信息"
                onClicked: root.activateWorkflow("about")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: "#dbe3ea"
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Rectangle {
                id: homeSessionRail
                objectName: "homeSessionRail"
                Layout.preferredWidth: Math.max(230, Math.min(292, root.width * 0.25))
                Layout.fillHeight: true
                color: "#e8edf3"
                border.color: "#bcc5cf"

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 5

                    Label {
                        text: "会话"
                        color: "#172434"
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }

                    Label {
                        text: "▾  新建"
                        color: "#263746"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    ScrollView {
                        objectName: "homeStartList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 170
                        clip: true
                        contentWidth: availableWidth

                        ColumnLayout {
                            width: parent.width
                            spacing: 2

                            Repeater {
                                model: root.workflows

                                delegate: Button {
                                    id: sessionButton
                                    required property var modelData
                                    objectName: "workflowCard_" + modelData.id
                                    Layout.fillWidth: true
                                    text: "    " + modelData.title
                                    flat: true
                                    activeFocusOnTab: true
                                    Accessible.name: "新建" + modelData.title + "会话"
                                    contentItem: Label {
                                        text: sessionButton.text
                                        color: sessionButton.enabled ? "#263746" : "#9aa4af"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: root.activateWorkflow(modelData.id)
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Return
                                                || event.key === Qt.Key_Enter
                                                || event.key === Qt.Key_Space) {
                                            root.activateWorkflow(modelData.id)
                                            event.accepted = true
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        text: "▸  自动保存"
                        color: "#172434"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Label {
                        objectName: "homeAutoSavedSessionsEmpty"
                        Layout.fillWidth: true
                        visible: root.autoSavedSessionCount === 0
                        text: root.totalAutoSavedSessionCount > 0
                            ? "    没有匹配的自动保存会话" : "    无可恢复会话"
                        color: "#64748b"
                        font.pixelSize: 11
                    }
                    ColumnLayout {
                        objectName: "homeAutoSavedSessionsList"
                        Layout.fillWidth: true
                        visible: root.autoSavedSessionCount > 0
                        spacing: 2

                        Repeater {
                            model: root.filteredAutoSavedSessions

                            delegate: Button {
                                id: autoSessionButton
                                required property int index
                                required property var modelData
                                objectName: "homeAutoSavedSession_" + index
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                flat: true
                                highlighted: root.selectedSessionGroup === "auto"
                                    && root.selectedSessionIndex === index
                                activeFocusOnTab: true
                                Accessible.name: "选择自动保存会话 " + modelData.title
                                ToolTip.visible: hovered
                                ToolTip.text: modelData.subtitle
                                onClicked: root.selectHomeSession("auto", index)
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Return
                                            || event.key === Qt.Key_Enter
                                            || event.key === Qt.Key_Space) {
                                        root.selectHomeSession("auto", index)
                                        event.accepted = true
                                    }
                                }

                                contentItem: Label {
                                    text: "    " + autoSessionButton.modelData.title
                                    color: autoSessionButton.highlighted ? "#ffffff" : "#172434"
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }

                    Label {
                        text: "▸  保存的会话"
                        color: "#172434"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Label {
                        objectName: "homeSavedSessionsEmpty"
                        Layout.fillWidth: true
                        visible: root.savedSessionCount === 0
                        text: root.totalSavedSessionCount > 0
                            ? "    没有匹配的保存会话" : "    尚无保存的会话"
                        color: "#64748b"
                        font.pixelSize: 11
                    }
                    ColumnLayout {
                        objectName: "homeSavedSessionsList"
                        Layout.fillWidth: true
                        visible: root.savedSessionCount > 0
                        spacing: 2

                        Repeater {
                            model: root.filteredSavedSessions
                            delegate: Button {
                                id: savedSessionButton
                                required property int index
                                required property var modelData
                                objectName: "homeSavedSession_" + index
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                flat: true
                                highlighted: root.selectedSessionGroup === "saved"
                                    && root.selectedSessionIndex === index
                                enabled: modelData.available
                                activeFocusOnTab: true
                                Accessible.name: "选择保存的会话 " + modelData.title
                                ToolTip.visible: hovered
                                ToolTip.text: modelData.path
                                onClicked: root.selectHomeSession("saved", index)
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Return
                                            || event.key === Qt.Key_Enter
                                            || event.key === Qt.Key_Space) {
                                        root.selectHomeSession("saved", index)
                                        event.accepted = true
                                    }
                                }
                                contentItem: Label {
                                    text: (savedSessionButton.modelData.locked
                                           ? "    [锁定] " : "    ")
                                        + savedSessionButton.modelData.title
                                    color: savedSessionButton.enabled ? "#172434" : "#9aa4af"
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }

                    TextField {
                        objectName: "homeSessionSearch"
                        Layout.fillWidth: true
                        placeholderText: "搜索会话"
                        text: root.sessionSearchText
                        onTextEdited: root.sessionSearchText = text
                        Accessible.name: "搜索会话"
                    }
                }
            }

            Rectangle {
                id: homePrimaryArea
                objectName: "homePrimaryArea"
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#ffffff"
                border.color: "#c7cdd4"

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    Label {
                        objectName: "homeSelectedSessionTitle"
                        text: root.hasSelectedSession
                            ? root.selectedSessionEntry.title : "选择或新建会话"
                        color: "#172434"
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        objectName: "homeSelectedSessionType"
                        text: root.hasSelectedSession
                            ? root.selectedSessionEntry.type : "从左侧新建工作流，或选择可恢复的会话。"
                        color: "#64748b"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        objectName: "homeSelectedLeftPath"
                        Layout.fillWidth: true
                        text: root.hasSelectedSession
                            ? "左：" + root.selectedSessionEntry.leftPath : "左：—"
                        color: "#263746"
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }
                    Label {
                        objectName: "homeSelectedRightPath"
                        Layout.fillWidth: true
                        text: root.hasSelectedSession
                            ? "右：" + root.selectedSessionEntry.rightPath : "右：—"
                        color: "#263746"
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }

                    RowLayout {
                        spacing: 8
                        Button {
                            objectName: "homeOpenSelectedSession"
                            text: "打开"
                            enabled: root.hasSelectedSession
                                && root.selectedSessionEntry.available
                            activeFocusOnTab: true
                            Accessible.name: "打开所选会话"
                            onClicked: root.openHomeSession(root.selectedSessionGroup,
                                root.selectedSessionEntry.sourceIndex)
                        }
                        Button {
                            objectName: "homeEditSelectedSession"
                            text: "编辑"
                            enabled: root.hasSelectedSession
                                && root.selectedSessionGroup === "saved"
                                && root.selectedSessionEntry.available
                            activeFocusOnTab: true
                            Accessible.name: "编辑所选保存会话"
                            onClicked: root.editHomeSession(root.selectedSessionGroup,
                                root.selectedSessionEntry.sourceIndex)
                            ToolTip.visible: hovered
                            ToolTip.text: enabled
                                ? "载入参数页，修改后按 Ctrl+S 保存"
                                : "请选择可用的保存会话"
                        }
                    }

                    RowLayout {
                        visible: root.selectedSessionGroup === "saved"
                            && root.hasSelectedSession
                        Layout.fillWidth: true
                        spacing: 8

                        TextField {
                            id: sessionNameEdit
                            objectName: "homeSessionNameEdit"
                            Layout.fillWidth: true
                            text: root.hasSelectedSession
                                ? root.selectedSessionEntry.title : ""
                            maximumLength: 128
                            Accessible.name: "保存会话名称"
                        }
                        Button {
                            objectName: "homeRenameSelectedSession"
                            text: "重命名"
                            enabled: root.hasSelectedSession
                                && root.selectedSessionGroup === "saved"
                                && root.selectedSessionEntry.available
                                && !root.selectedSessionEntry.legacy
                                && !root.selectedSessionEntry.locked
                            onClicked: root.renameHomeSession(
                                root.selectedSessionEntry.sourceIndex,
                                sessionNameEdit.text)
                        }
                        Button {
                            objectName: "homeLockSelectedSession"
                            text: root.hasSelectedSession
                                && root.selectedSessionEntry.locked ? "解锁" : "锁定"
                            enabled: root.hasSelectedSession
                                && root.selectedSessionGroup === "saved"
                                && root.selectedSessionEntry.available
                                && !root.selectedSessionEntry.legacy
                            onClicked: root.setHomeSessionLocked(
                                root.selectedSessionEntry.sourceIndex,
                                !root.selectedSessionEntry.locked)
                        }
                        Button {
                            objectName: "homeDeleteSelectedSession"
                            text: "删除"
                            enabled: root.hasSelectedSession
                                && root.selectedSessionGroup === "saved"
                                && !root.selectedSessionEntry.locked
                            onClicked: root.removeHomeSession(
                                root.selectedSessionEntry.sourceIndex)
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: "#d5dbe2"
                    }

                    Label {
                        text: "新建比较"
                        color: "#172434"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }

                    GridLayout {
                        objectName: "homePrimaryActions"
                        Layout.fillWidth: true
                        columns: width >= 620 ? 3 : 2
                        columnSpacing: 8
                        rowSpacing: 8

                        Repeater {
                            model: [
                                root.workflows[2],
                                root.workflows[0],
                                root.workflows[1],
                                root.workflows[6]
                            ]

                            delegate: Button {
                                id: primaryButton
                                required property var modelData
                                objectName: "homePrimaryAction_" + modelData.id
                                Layout.fillWidth: true
                                Layout.preferredHeight: 56
                                text: modelData.title
                                activeFocusOnTab: true
                                Accessible.name: "打开" + modelData.title
                                onClicked: root.activateWorkflow(modelData.id)
                            }
                        }
                    }

                    Rectangle {
                        objectName: "homeDropHint"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 64
                        color: "#f4f7fa"
                        border.color: "#a8b6c4"

                        Label {
                            anchors.fill: parent
                            anchors.margins: 14
                            text: "拖放两个文件或两个文件夹开始比较"
                            color: "#64748b"
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: Text.AlignHCenter
                        }
                        DropArea {
                            anchors.fill: parent
                            onEntered: drag => {
                                if (drag.hasUrls) drag.acceptProposedAction()
                                else drag.accepted = false
                            }
                            onDropped: drop => {
                                if (drop.hasUrls) {
                                    root.openDroppedUrls(drop.urls)
                                    drop.acceptProposedAction()
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }
            }
        }
    }
}
