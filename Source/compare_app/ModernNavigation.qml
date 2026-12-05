pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "modernNavigationRoot"

    // qmllint disable unqualified
    readonly property bool darkMode: workspace ? workspace.darkTheme : false
    readonly property string themeMode: workspace ? workspace.themeMode : "system"
    readonly property color dynAccent: workspace && workspace.accentHex ? workspace.accentHex : (darkMode ? "#60a5fa" : "#2563eb")
    readonly property color dynAccentSoft: workspace && workspace.accentSoftHex ? workspace.accentSoftHex : (darkMode ? "#1c3147" : "#dbeafe")
    readonly property string dynAccentFg: workspace && workspace.accentFgHex ? workspace.accentFgHex : (darkMode ? "60a5fa" : "2563eb")
    readonly property var savedSessions: workspace ? workspace.savedSessionEntries : []
    readonly property var autoSavedSessions: workspace ? workspace.savedEntries : []
    readonly property string versionText: applicationVersion + " · 会话主页"
    readonly property string shortVersion: applicationVersion
    // qmllint enable unqualified

    readonly property color bgCanvas: darkMode ? "#16191e" : "#f3f4f6"
    readonly property color bgHeader: darkMode ? "#1b1f26" : "#ffffff"
    readonly property color bgRail: darkMode ? "#191d24" : "#f8f9fb"
    readonly property color bgCard: darkMode ? "#1e222a" : "#ffffff"
    readonly property color bgCardHover: darkMode ? "#252b36" : "#f8fbff"
    readonly property color bgSubtle: darkMode ? "#222731" : "#f3f5f8"
    readonly property color bgPillActive: dynAccentSoft
    readonly property color borderHairline: darkMode ? "#2a303b" : "#e2e6ec"
    readonly property color borderControl: darkMode ? "#353e4c" : "#d0d7e2"
    readonly property color textPrimary: darkMode ? "#e6edf3" : "#111827"
    readonly property color textSecondary: darkMode ? "#9aa4b2" : "#525e6c"
    readonly property color textMuted: darkMode ? "#6c7685" : "#8792a2"
    readonly property color accent: dynAccent
    readonly property color accentSolid: dynAccent
    readonly property color accentSolidHover: darkMode ? "#93c5fd" : "#1d4ed8"
    readonly property color dangerText: darkMode ? "#ff8a8a" : "#c42b1c"
    readonly property color dangerBorder: darkMode ? "#6e3036" : "#f0b9b4"
    readonly property color dangerBgHover: darkMode ? "#3b2328" : "#fef2f2"
    readonly property string iconHex: darkMode ? "dce3ec" : "2c3440"
    readonly property string iconMutedHex: darkMode ? "8b949e" : "64748b"
    readonly property string iconAccentHex: dynAccentFg

    color: bgCanvas

    readonly property int workflowCount: workflows.length
    readonly property string workflowIds: "binary,folder,text,merge,image,archive,table,executable,media,registry"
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

    function lockHome(index, locked) {
        // qmllint disable unqualified
        workspace.lockHome(index, locked)
        // qmllint enable unqualified
    }

    function setTheme(mode) {
        // qmllint disable unqualified
        if (workspace) workspace.setThemeMode(mode)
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

    function iconUrl(name, hex) {
        return "image://themeicon/" + name + "/" + hex
    }

    readonly property var workflows: [
        { id: "binary", icon: "binary", title: "二进制比较", description: "64 位流式十六进制差异浏览与编辑", accent: "0284c7", accentDark: "38bdf8" },
        { id: "folder", icon: "foldercompare", title: "文件夹比较", description: "递归目录树对比、过滤与安全同步", accent: "15803d", accentDark: "4ade80" },
        { id: "text", icon: "text", title: "文本比较", description: "双栏行级与字符级差异、书签与编辑", accent: "7c3aed", accentDark: "a78bfa" },
        { id: "merge", icon: "merge", title: "三方文本合并", description: "基于基准文件解决左右冲突并输出", accent: "9333ea", accentDark: "c084fc" },
        { id: "image", icon: "image", title: "图像比较", description: "并排原图、差异叠加与容差分析", accent: "db2777", accentDark: "f472b6" },
        { id: "archive", icon: "archive", title: "ZIP / ZIP64", description: "只读比对压缩包条目、大小与校验", accent: "d97706", accentDark: "fbbf24" },
        { id: "table", icon: "table", title: "表格比较", description: "CSV / TSV / HTML / XLSX 关键列比对", accent: "0891b2", accentDark: "22d3ee" },
        { id: "executable", icon: "executable", title: "EXE / DLL 信息", description: "比对 Windows PE 架构与版本资源", accent: "475569", accentDark: "94a3b8" },
        { id: "media", icon: "media", title: "媒体标签", description: "比对音视频编码参数与元数据标签", accent: "e11d48", accentDark: "fb7185" },
        { id: "registry", icon: "registry", title: "注册表导出", description: "比对两个 .reg 文件的键、值与数据", accent: "4f46e5", accentDark: "818cf8" }
    ]

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Compact utility strip (brand/tabs live in the unified Win11 TitleBar)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            color: root.bgHeader

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10

                Image {
                    objectName: "brandIcon"
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    source: "qrc:/app/app_icon_1024.png"
                    sourceSize.width: 44
                    sourceSize.height: 44
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    mipmap: true
                }

                Label {
                    text: "Compare"
                    color: root.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    Layout.preferredHeight: 20
                    Layout.preferredWidth: versionPillLabel.implicitWidth + 14
                    radius: 10
                    color: root.bgPillActive

                    Label {
                        id: versionPillLabel
                        anchors.centerIn: parent
                        text: root.shortVersion
                        color: root.accent
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }

                Button {
                    id: cmdPaletteBtn
                    objectName: "homeCmdPaletteButton"
                    Layout.preferredHeight: 28
                    implicitWidth: cmdBtnRow.implicitWidth + 18
                    activeFocusOnTab: true
                    Accessible.name: "打开全局命令面板"
                    onClicked: {
                        // qmllint disable unqualified
                        if (workspace) workspace.openCmdPalette()
                        // qmllint enable unqualified
                    }
                    background: Rectangle {
                        radius: 7
                        color: cmdPaletteBtn.hovered ? root.bgPillActive : root.bgSubtle
                        border.width: 1
                        border.color: cmdPaletteBtn.hovered ? root.accent : root.borderHairline
                    }
                    contentItem: RowLayout {
                        id: cmdBtnRow
                        spacing: 6
                        Image {
                            Layout.preferredWidth: 13
                            Layout.preferredHeight: 13
                            source: root.iconUrl("search", cmdPaletteBtn.hovered ? root.iconAccentHex : root.iconMutedHex)
                            sourceSize.width: 26
                            sourceSize.height: 26
                            smooth: true
                        }
                        Label {
                            text: "快速命令  Ctrl+K"
                            color: cmdPaletteBtn.hovered ? root.accent : root.textSecondary
                            font.pixelSize: 11
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Theme mode segmented control
                Rectangle {
                    objectName: "themeModeSwitcher"
                    Layout.preferredHeight: 32
                    Layout.preferredWidth: themeRow.implicitWidth + 6
                    radius: 8
                    color: root.bgSubtle
                    border.width: 1
                    border.color: root.borderHairline

                    RowLayout {
                        id: themeRow
                        anchors.centerIn: parent
                        spacing: 2

                        Repeater {
                            model: [
                                { mode: "system", icon: "monitor", label: "系统", tip: "跟随 Windows 系统浅/深主题" },
                                { mode: "light", icon: "sun", label: "浅色", tip: "切换到现代浅色主题" },
                                { mode: "dark", icon: "moon", label: "深色", tip: "切换到现代深色主题" }
                            ]

                            delegate: Button {
                                id: themeBtn
                                required property var modelData
                                readonly property bool active: root.themeMode === modelData.mode
                                objectName: "themeMode_" + modelData.mode
                                Layout.preferredHeight: 26
                                implicitWidth: themeBtnContent.implicitWidth + 16
                                activeFocusOnTab: true
                                Accessible.name: modelData.tip
                                ToolTip.visible: hovered
                                ToolTip.text: modelData.tip
                                onClicked: root.setTheme(modelData.mode)

                                background: Rectangle {
                                    radius: 6
                                    color: themeBtn.active
                                        ? root.bgCard
                                        : (themeBtn.hovered ? root.bgCardHover : "transparent")
                                    border.width: themeBtn.active ? 1 : 0
                                    border.color: root.borderHairline
                                }
                                contentItem: RowLayout {
                                    id: themeBtnContent
                                    spacing: 4
                                    Image {
                                        Layout.preferredWidth: 13
                                        Layout.preferredHeight: 13
                                        source: root.iconUrl(
                                            themeBtn.modelData.icon,
                                            themeBtn.active ? root.iconAccentHex : root.iconMutedHex)
                                        sourceSize.width: 26
                                        sourceSize.height: 26
                                        smooth: true
                                    }
                                    Label {
                                        text: themeBtn.modelData.label
                                        color: themeBtn.active ? root.textPrimary : root.textSecondary
                                        font.pixelSize: 11
                                        font.weight: themeBtn.active ? Font.DemiBold : Font.Normal
                                    }
                                }
                            }
                        }
                    }
                }

                // Header utility ghost buttons
                Repeater {
                    model: [
                        { id: "help", icon: "help", text: "使用帮助" },
                        { id: "settings", icon: "settings", text: "设置" },
                        { id: "about", icon: "info", text: "软件信息" }
                    ]

                    delegate: Button {
                        id: headerBtn
                        required property var modelData
                        objectName: "nav_" + modelData.id
                        Layout.preferredHeight: 32
                        implicitWidth: headerBtnRow.implicitWidth + 18
                        activeFocusOnTab: true
                        Accessible.name: modelData.text
                        onClicked: root.activateWorkflow(modelData.id)

                        background: Rectangle {
                            radius: 7
                            color: headerBtn.down
                                ? root.bgPillActive
                                : (headerBtn.hovered ? root.bgSubtle : "transparent")
                            border.width: headerBtn.hovered ? 1 : 0
                            border.color: root.borderHairline
                        }
                        contentItem: RowLayout {
                            id: headerBtnRow
                            spacing: 6
                            Image {
                                Layout.preferredWidth: 14
                                Layout.preferredHeight: 14
                                source: root.iconUrl(headerBtn.modelData.icon, root.iconMutedHex)
                                sourceSize.width: 28
                                sourceSize.height: 28
                                smooth: true
                            }
                            Label {
                                text: headerBtn.modelData.text
                                color: root.textPrimary
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: root.borderHairline
            }
        }

        // Main two-column workspace
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Left sidebar rail
            Rectangle {
                id: homeSessionRail
                objectName: "homeSessionRail"
                Layout.preferredWidth: Math.max(236, Math.min(284, root.width * 0.24))
                Layout.fillHeight: true
                color: root.bgRail

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    // Rounded search box
                    TextField {
                        id: sessionSearchField
                        objectName: "homeSessionSearch"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 32
                        placeholderText: "搜索会话或路径..."
                        placeholderTextColor: root.textMuted
                        color: root.textPrimary
                        font.pixelSize: 12
                        text: root.sessionSearchText
                        leftPadding: 10
                        rightPadding: 10
                        onTextEdited: root.sessionSearchText = text
                        Accessible.name: "搜索会话"
                        background: Rectangle {
                            radius: 7
                            color: root.bgCard
                            border.width: sessionSearchField.activeFocus ? 2 : 1
                            border.color: sessionSearchField.activeFocus ? root.accent : root.borderControl
                        }
                    }

                    Label {
                        text: "新建比较"
                        color: root.textMuted
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        Layout.topMargin: 2
                        Layout.leftMargin: 6
                    }

                    ScrollView {
                        objectName: "homeStartList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 160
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
                                    Layout.preferredHeight: 32
                                    activeFocusOnTab: true
                                    Accessible.name: "新建" + modelData.title + "会话"
                                    onClicked: root.activateWorkflow(modelData.id)
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Return
                                                || event.key === Qt.Key_Enter
                                                || event.key === Qt.Key_Space) {
                                            root.activateWorkflow(modelData.id)
                                            event.accepted = true
                                        }
                                    }

                                    background: Rectangle {
                                        radius: 6
                                        color: sessionButton.down
                                            ? root.bgPillActive
                                            : (sessionButton.hovered ? root.bgSubtle : "transparent")
                                    }

                                    contentItem: RowLayout {
                                        spacing: 9
                                        Image {
                                            Layout.leftMargin: 4
                                            Layout.preferredWidth: 16
                                            Layout.preferredHeight: 16
                                            source: root.iconUrl(
                                                sessionButton.modelData.icon,
                                                root.darkMode
                                                    ? sessionButton.modelData.accentDark
                                                    : sessionButton.modelData.accent)
                                            sourceSize.width: 32
                                            sourceSize.height: 32
                                            smooth: true
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: sessionButton.modelData.title
                                            color: sessionButton.enabled ? root.textPrimary : root.textMuted
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: root.borderHairline
                    }

                    Label {
                        text: "自动保存"
                        color: root.textMuted
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        Layout.leftMargin: 6
                    }
                    Label {
                        objectName: "homeAutoSavedSessionsEmpty"
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        visible: root.autoSavedSessionCount === 0
                        text: root.totalAutoSavedSessionCount > 0
                            ? "没有匹配的自动保存会话" : "无可恢复会话"
                        color: root.textMuted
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
                                readonly property bool selected: root.selectedSessionGroup === "auto"
                                    && root.selectedSessionIndex === index
                                objectName: "homeAutoSavedSession_" + index
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                highlighted: selected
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

                                background: Rectangle {
                                    radius: 6
                                    color: autoSessionButton.selected
                                        ? root.bgPillActive
                                        : (autoSessionButton.hovered ? root.bgSubtle : "transparent")
                                    Rectangle {
                                        visible: autoSessionButton.selected
                                        anchors.left: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 3
                                        height: 16
                                        radius: 2
                                        color: root.accent
                                    }
                                }
                                contentItem: Label {
                                    leftPadding: 10
                                    text: autoSessionButton.modelData.title
                                    color: autoSessionButton.selected ? root.accent : root.textPrimary
                                    font.pixelSize: 12
                                    font.weight: autoSessionButton.selected ? Font.DemiBold : Font.Normal
                                    elide: Text.ElideMiddle
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }

                    Label {
                        text: "保存的会话"
                        color: root.textMuted
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        Layout.topMargin: 2
                        Layout.leftMargin: 6
                    }
                    Label {
                        objectName: "homeSavedSessionsEmpty"
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        visible: root.savedSessionCount === 0
                        text: root.totalSavedSessionCount > 0
                            ? "没有匹配的保存会话" : "尚无保存的会话"
                        color: root.textMuted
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
                                readonly property bool selected: root.selectedSessionGroup === "saved"
                                    && root.selectedSessionIndex === index
                                objectName: "homeSavedSession_" + index
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                highlighted: selected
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

                                background: Rectangle {
                                    radius: 6
                                    color: savedSessionButton.selected
                                        ? root.bgPillActive
                                        : (savedSessionButton.hovered ? root.bgSubtle : "transparent")
                                    Rectangle {
                                        visible: savedSessionButton.selected
                                        anchors.left: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 3
                                        height: 16
                                        radius: 2
                                        color: root.accent
                                    }
                                }
                                contentItem: Label {
                                    leftPadding: 10
                                    text: (savedSessionButton.modelData.locked ? "[锁定] " : "")
                                        + savedSessionButton.modelData.title
                                    color: !savedSessionButton.enabled
                                        ? root.textMuted
                                        : (savedSessionButton.selected ? root.accent : root.textPrimary)
                                    font.pixelSize: 12
                                    font.weight: savedSessionButton.selected ? Font.DemiBold : Font.Normal
                                    elide: Text.ElideMiddle
                                    verticalAlignment: Text.AlignVCenter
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
                    color: root.borderHairline
                }
            }

            // Right primary workspace
            Rectangle {
                id: homePrimaryArea
                objectName: "homePrimaryArea"
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: root.bgCanvas

                ScrollView {
                    anchors.fill: parent
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: parent.width
                        spacing: 16

                        Item { Layout.preferredHeight: 6 }

                        // Quick Start cards section
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Label {
                                    text: "快速开始"
                                    color: root.textPrimary
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                }

                                Item { Layout.fillWidth: true }

                                Button {
                                    id: clipboardCompareBtn
                                    objectName: "homeClipboardCompareButton"
                                    Layout.preferredHeight: 30
                                    implicitWidth: clipBtnContent.implicitWidth + 20
                                    activeFocusOnTab: true
                                    Accessible.name: "剪贴板比较"
                                    ToolTip.visible: hovered
                                    ToolTip.text: "新建剪贴板文本比较，粘贴两段文本即时对比 (Ctrl+Shift+C)"
                                    onClicked: root.activateWorkflow("clipboard")

                                    background: Rectangle {
                                        radius: 7
                                        color: clipboardCompareBtn.hovered ? root.bgPillActive : root.bgCard
                                        border.width: 1
                                        border.color: clipboardCompareBtn.hovered ? root.accent : root.borderControl
                                    }
                                    contentItem: RowLayout {
                                        id: clipBtnContent
                                        spacing: 6
                                        Image {
                                            Layout.preferredWidth: 14
                                            Layout.preferredHeight: 14
                                            source: root.iconUrl(
                                                "clipboard",
                                                clipboardCompareBtn.hovered ? root.iconAccentHex : root.iconHex)
                                            sourceSize.width: 28
                                            sourceSize.height: 28
                                            smooth: true
                                        }
                                        Label {
                                            text: "剪贴板比较"
                                            color: clipboardCompareBtn.hovered ? root.accent : root.textPrimary
                                            font.pixelSize: 12
                                            font.weight: Font.Medium
                                        }
                                    }
                                }
                            }

                            GridLayout {
                                objectName: "homePrimaryActions"
                                Layout.fillWidth: true
                                columns: root.width >= 960 ? 4 : 2
                                columnSpacing: 12
                                rowSpacing: 12

                                Repeater {
                                    model: [
                                        root.workflows[2],
                                        root.workflows[0],
                                        root.workflows[1],
                                        root.workflows[6]
                                    ]

                                    delegate: Button {
                                        id: primaryCard
                                        required property var modelData
                                        readonly property string cardAccent: root.darkMode
                                            ? modelData.accentDark : modelData.accent
                                        objectName: "homePrimaryAction_" + modelData.id
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 96
                                        activeFocusOnTab: true
                                        Accessible.name: "打开" + modelData.title
                                        onClicked: root.activateWorkflow(modelData.id)

                                        background: Rectangle {
                                            radius: 10
                                            color: primaryCard.down
                                                ? root.bgPillActive
                                                : (primaryCard.hovered ? root.bgCardHover : root.bgCard)
                                            border.width: primaryCard.hovered || primaryCard.activeFocus ? 1.5 : 1
                                            border.color: primaryCard.hovered || primaryCard.activeFocus
                                                ? "#" + primaryCard.cardAccent
                                                : root.borderHairline
                                        }

                                        contentItem: RowLayout {
                                            spacing: 12

                                            Rectangle {
                                                Layout.leftMargin: 4
                                                Layout.preferredWidth: 40
                                                Layout.preferredHeight: 40
                                                radius: 10
                                                color: Qt.rgba(
                                                    parseInt(primaryCard.cardAccent.substring(0, 2), 16) / 255.0,
                                                    parseInt(primaryCard.cardAccent.substring(2, 4), 16) / 255.0,
                                                    parseInt(primaryCard.cardAccent.substring(4, 6), 16) / 255.0,
                                                    root.darkMode ? 0.18 : 0.11)

                                                Image {
                                                    anchors.centerIn: parent
                                                    width: 20
                                                    height: 20
                                                    source: root.iconUrl(primaryCard.modelData.icon, primaryCard.cardAccent)
                                                    sourceSize.width: 40
                                                    sourceSize.height: 40
                                                    smooth: true
                                                }
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 3
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: primaryCard.modelData.title
                                                    color: root.textPrimary
                                                    font.pixelSize: 13
                                                    font.weight: Font.DemiBold
                                                    elide: Text.ElideRight
                                                }
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: primaryCard.modelData.description
                                                    color: root.textSecondary
                                                    font.pixelSize: 11
                                                    wrapMode: Text.WordWrap
                                                    maximumLineCount: 2
                                                    elide: Text.ElideRight
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Selected Session Detail Card
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            Layout.preferredHeight: sessionCardCol.implicitHeight + 32
                            radius: 10
                            color: root.bgCard
                            border.width: 1
                            border.color: root.borderHairline

                            ColumnLayout {
                                id: sessionCardCol
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Label {
                                        objectName: "homeSelectedSessionTitle"
                                        text: root.hasSelectedSession
                                            ? root.selectedSessionEntry.title : "选择或新建会话"
                                        color: root.textPrimary
                                        font.pixelSize: 16
                                        font.weight: Font.DemiBold
                                    }

                                    Rectangle {
                                        visible: root.hasSelectedSession
                                        Layout.preferredHeight: 22
                                        Layout.preferredWidth: sessionTypeBadge.implicitWidth + 14
                                        radius: 6
                                        color: root.bgSubtle
                                        Label {
                                            id: sessionTypeBadge
                                            anchors.centerIn: parent
                                            text: root.hasSelectedSession ? root.selectedSessionEntry.type : ""
                                            color: root.textSecondary
                                            font.pixelSize: 11
                                        }
                                    }

                                    Item { Layout.fillWidth: true }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    objectName: "homeSelectedSessionType"
                                    visible: !root.hasSelectedSession
                                    text: root.hasSelectedSession
                                        ? root.selectedSessionEntry.type : "从左侧列表或上方卡片发起比较，也可以选择最近会话继续。"
                                    color: root.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: pathInfoCol.implicitHeight + 16
                                    radius: 8
                                    color: root.bgSubtle

                                    ColumnLayout {
                                        id: pathInfoCol
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 4

                                        Label {
                                            objectName: "homeSelectedLeftPath"
                                            Layout.fillWidth: true
                                            text: root.hasSelectedSession
                                                ? "左：" + root.selectedSessionEntry.leftPath : "左：—"
                                            color: root.textPrimary
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                        }
                                        Label {
                                            objectName: "homeSelectedRightPath"
                                            Layout.fillWidth: true
                                            text: root.hasSelectedSession
                                                ? "右：" + root.selectedSessionEntry.rightPath : "右：—"
                                            color: root.textPrimary
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                        }
                                    }
                                }

                                RowLayout {
                                    spacing: 8

                                    Button {
                                        id: openSessionBtn
                                        objectName: "homeOpenSelectedSession"
                                        Layout.preferredHeight: 32
                                        implicitWidth: 86
                                        text: "打开"
                                        enabled: root.hasSelectedSession
                                            && root.selectedSessionEntry.available
                                        activeFocusOnTab: true
                                        Accessible.name: "打开所选会话"
                                        onClicked: root.openHomeSession(root.selectedSessionGroup,
                                            root.selectedSessionEntry.sourceIndex)

                                        background: Rectangle {
                                            radius: 7
                                            color: !openSessionBtn.enabled
                                                ? root.bgSubtle
                                                : (openSessionBtn.hovered ? root.accentSolidHover : root.accentSolid)
                                        }
                                        contentItem: Label {
                                            text: openSessionBtn.text
                                            color: openSessionBtn.enabled ? "#ffffff" : root.textMuted
                                            font.pixelSize: 12
                                            font.weight: Font.DemiBold
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }

                                    Button {
                                        id: editSessionBtn
                                        objectName: "homeEditSelectedSession"
                                        Layout.preferredHeight: 32
                                        implicitWidth: 86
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

                                        background: Rectangle {
                                            radius: 7
                                            color: editSessionBtn.hovered && editSessionBtn.enabled
                                                ? root.bgSubtle : root.bgCard
                                            border.width: 1
                                            border.color: editSessionBtn.enabled ? root.borderControl : root.borderHairline
                                        }
                                        contentItem: Label {
                                            text: editSessionBtn.text
                                            color: editSessionBtn.enabled ? root.textPrimary : root.textMuted
                                            font.pixelSize: 12
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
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
                                        Layout.preferredHeight: 32
                                        color: root.textPrimary
                                        font.pixelSize: 12
                                        leftPadding: 10
                                        rightPadding: 10
                                        text: root.hasSelectedSession
                                            ? root.selectedSessionEntry.title : ""
                                        maximumLength: 128
                                        Accessible.name: "保存会话名称"
                                        background: Rectangle {
                                            radius: 7
                                            color: root.bgSubtle
                                            border.width: sessionNameEdit.activeFocus ? 2 : 1
                                            border.color: sessionNameEdit.activeFocus ? root.accent : root.borderControl
                                        }
                                    }
                                    Button {
                                        id: renameBtn
                                        objectName: "homeRenameSelectedSession"
                                        Layout.preferredHeight: 32
                                        implicitWidth: 74
                                        text: "重命名"
                                        enabled: root.hasSelectedSession
                                            && root.selectedSessionGroup === "saved"
                                            && root.selectedSessionEntry.available
                                            && !root.selectedSessionEntry.legacy
                                            && !root.selectedSessionEntry.locked
                                        onClicked: root.renameHomeSession(
                                            root.selectedSessionEntry.sourceIndex,
                                            sessionNameEdit.text)
                                        background: Rectangle {
                                            radius: 7
                                            color: renameBtn.hovered && renameBtn.enabled ? root.bgSubtle : root.bgCard
                                            border.width: 1
                                            border.color: renameBtn.enabled ? root.borderControl : root.borderHairline
                                        }
                                        contentItem: Label {
                                            text: renameBtn.text
                                            color: renameBtn.enabled ? root.textPrimary : root.textMuted
                                            font.pixelSize: 12
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }
                                    Button {
                                        id: lockBtn
                                        objectName: "homeLockSelectedSession"
                                        Layout.preferredHeight: 32
                                        implicitWidth: 66
                                        text: root.hasSelectedSession
                                            && root.selectedSessionEntry.locked ? "解锁" : "锁定"
                                        enabled: root.hasSelectedSession
                                            && root.selectedSessionGroup === "saved"
                                            && root.selectedSessionEntry.available
                                            && !root.selectedSessionEntry.legacy
                                        onClicked: root.lockHome(
                                            root.selectedSessionEntry.sourceIndex,
                                            !root.selectedSessionEntry.locked)
                                        background: Rectangle {
                                            radius: 7
                                            color: lockBtn.hovered && lockBtn.enabled ? root.bgSubtle : root.bgCard
                                            border.width: 1
                                            border.color: lockBtn.enabled ? root.borderControl : root.borderHairline
                                        }
                                        contentItem: Label {
                                            text: lockBtn.text
                                            color: lockBtn.enabled ? root.textPrimary : root.textMuted
                                            font.pixelSize: 12
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }
                                    Button {
                                        id: deleteBtn
                                        objectName: "homeDeleteSelectedSession"
                                        Layout.preferredHeight: 32
                                        implicitWidth: 66
                                        text: "删除"
                                        enabled: root.hasSelectedSession
                                            && root.selectedSessionGroup === "saved"
                                            && !root.selectedSessionEntry.locked
                                        onClicked: root.removeHomeSession(
                                            root.selectedSessionEntry.sourceIndex)
                                        background: Rectangle {
                                            radius: 7
                                            color: deleteBtn.hovered && deleteBtn.enabled ? root.dangerBgHover : root.bgCard
                                            border.width: 1
                                            border.color: deleteBtn.enabled ? root.dangerBorder : root.borderHairline
                                        }
                                        contentItem: Label {
                                            text: deleteBtn.text
                                            color: deleteBtn.enabled ? root.dangerText : root.textMuted
                                            font.pixelSize: 12
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }
                                }
                            }
                        }

                        // Hero Drag & Drop zone
                        Rectangle {
                            id: dropZone
                            objectName: "homeDropHint"
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            Layout.preferredHeight: 96
                            radius: 12
                            color: homeDropArea.containsDrag ? root.bgPillActive : root.bgCard
                            border.width: homeDropArea.containsDrag ? 2 : 1
                            border.color: homeDropArea.containsDrag ? root.accent : root.accent

                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 14

                                Rectangle {
                                    Layout.preferredWidth: 40
                                    Layout.preferredHeight: 40
                                    radius: 10
                                    color: root.bgPillActive
                                    Image {
                                        anchors.centerIn: parent
                                        width: 20
                                        height: 20
                                        source: root.iconUrl("upload", root.iconAccentHex)
                                        sourceSize.width: 40
                                        sourceSize.height: 40
                                        smooth: true
                                    }
                                }

                                ColumnLayout {
                                    spacing: 3
                                    Label {
                                        text: "拖放两个文件或两个文件夹开始比较"
                                        color: homeDropArea.containsDrag ? root.accent : root.textPrimary
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                    Label {
                                        text: "自动识别文本、文件夹、表格、图片、归档或二进制类型，或按 Ctrl+K 快速检索命令"
                                        color: root.textSecondary
                                        font.pixelSize: 11
                                    }
                                }
                            }

                            DropArea {
                                id: homeDropArea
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

                        Item { Layout.preferredHeight: 16 }
                    }
                }
            }
        }
    }
}
