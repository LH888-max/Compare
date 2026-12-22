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

    readonly property color bgCanvas: darkMode ? "#0f1115" : "#f6f7f9"
    readonly property color bgRail: darkMode ? "#14171d" : "#ffffff"
    readonly property color bgCard: darkMode ? "#161920" : "#ffffff"
    readonly property color bgCardHover: darkMode ? "#1e232e" : "#f8fbff"
    readonly property color bgSubtle: darkMode ? "#1d212a" : "#f1f4f8"
    readonly property color bgPillActive: dynAccentSoft
    readonly property color borderHairline: darkMode ? "#262b36" : "#e2e8f0"
    readonly property color borderControl: darkMode ? "#343b49" : "#cbd5e1"
    readonly property color textPrimary: darkMode ? "#e8ecf4" : "#1e293b"
    readonly property color textSecondary: darkMode ? "#cbd5e1" : "#475569"
    readonly property color textMuted: darkMode ? "#94a3b8" : "#64748b"
    readonly property color accent: dynAccent
    readonly property color accentFill: darkMode ? "#2563eb" : dynAccent
    readonly property color accentFillHover: darkMode ? "#3b82f6" : "#1d4ed8"
    readonly property color dangerText: darkMode ? "#fca5a5" : "#dc2626"
    readonly property color dangerBorder: darkMode ? "#7f1d1d" : "#fecaca"
    readonly property color dangerBgHover: darkMode ? "#3a1f24" : "#fef2f2"
    readonly property string iconHex: darkMode ? "dce3ec" : "2c3440"
    readonly property string iconMutedHex: darkMode ? "94a3b8" : "64748b"
    readonly property string iconAccentHex: dynAccentFg

    color: bgCanvas

    readonly property int workflowCount: workflows.length
    readonly property string workflowIds: "binary,folder,foldersync,text,merge,foldermerge,image,archive,table,executable,media,registry"
    property string sessionSearchText: ""
    property string selectedFolderFilter: ""
    property var collapsedFolders: ({})
    readonly property var savedFolders: {
        let seen = Object.create(null)
        let out = []
        for (let i = 0; i < savedSessions.length; ++i) {
            const f = savedSessions[i].folder ? String(savedSessions[i].folder) : "默认"
            if (!seen[f]) {
                seen[f] = true
                out.push(f)
            }
        }
        return out
    }
    readonly property var filteredSavedSessions: savedSessions.filter(
        entry => root.sessionMatches(entry)
                 && (root.selectedFolderFilter.length === 0
                     || (entry.folder ? String(entry.folder) : "默认") === root.selectedFolderFilter
                     || (entry.folder ? String(entry.folder) : "默认").indexOf(root.selectedFolderFilter + "/") === 0))
    readonly property var savedSessionTreeRows: {
        const list = root.filteredSavedSessions
        const searching = root.sessionSearchText.trim().length > 0
        const rows = []
        let flatIdx = 0

        const pinned = list.filter(e => Boolean(e.pinned))
        if (pinned.length > 0) {
            rows.push({ kind: "section", label: "已置顶", count: pinned.length, depth: 0, path: "__pinned__" })
            for (let i = 0; i < pinned.length; ++i) {
                rows.push({ kind: "session", entry: pinned[i], depth: 0, flatIndex: flatIdx++, pinnedRow: true })
            }
        }

        const rootNode = { name: "", path: "", children: Object.create(null), order: [], sessions: [] }
        for (let i = 0; i < list.length; ++i) {
            const e = list[i]
            const folderPath = e.folder ? String(e.folder) : "默认"
            const parts = folderPath.split("/").filter(p => p.length > 0)
            let cur = rootNode
            let acc = ""
            for (let d = 0; d < parts.length; ++d) {
                const seg = parts[d]
                acc = acc.length > 0 ? (acc + "/" + seg) : seg
                if (!cur.children[seg]) {
                    cur.children[seg] = { name: seg, path: acc, children: Object.create(null), order: [], sessions: [] }
                    cur.order.push(seg)
                }
                cur = cur.children[seg]
            }
            cur.sessions.push(e)
        }

        const singleDefault = rootNode.order.length === 1 && rootNode.order[0] === "默认"
            && rootNode.children["默认"].order.length === 0
        function countSubtree(node) {
            let n = node.sessions.length
            for (let i = 0; i < node.order.length; ++i) {
                n += countSubtree(node.children[node.order[i]])
            }
            return n
        }
        function emitNode(node, depth) {
            const sorted = node.order.slice().sort((a, b) => a.localeCompare(b))
            for (let i = 0; i < sorted.length; ++i) {
                const child = node.children[sorted[i]]
                const collapsed = !searching && Boolean(root.collapsedFolders[child.path])
                const cnt = countSubtree(child)
                if (!singleDefault) {
                    rows.push({ kind: "folder", name: child.name, path: child.path,
                                depth: depth, count: cnt, expanded: !collapsed })
                }
                if (!collapsed) {
                    emitNode(child, singleDefault ? depth : (depth + 1))
                    for (let j = 0; j < child.sessions.length; ++j) {
                        rows.push({ kind: "session", entry: child.sessions[j],
                                    depth: singleDefault ? depth : (depth + 1),
                                    flatIndex: flatIdx++, pinnedRow: false })
                    }
                }
            }
        }
        emitNode(rootNode, 0)
        return rows
    }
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

    function promptHomeSessionFolder(index) {
        // qmllint disable unqualified
        workspace.promptHomeSessionFolder(index)
        // qmllint enable unqualified
    }

    function togglePinHomeSession(index) {
        // qmllint disable unqualified
        workspace.togglePinHomeSession(index)
        // qmllint enable unqualified
    }

    function openHomeSessionFolder(folderPath) {
        // qmllint disable unqualified
        workspace.openHomeSessionFolder(folderPath)
        // qmllint enable unqualified
    }

    function toggleFolderExpanded(folderPath) {
        const next = Object.assign({}, collapsedFolders)
        next[folderPath] = !next[folderPath]
        collapsedFolders = next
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
                          + (entry.folder ? String(entry.folder) : "") + " "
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
        { id: "binary", icon: "binary", title: "二进制比较", description: "64 位流式十六进制浏览与编辑", accent: "0284c7", accentDark: "38bdf8" },
        { id: "folder", icon: "foldercompare", title: "文件夹比较", description: "递归目录树对比、过滤与快照", accent: "15803d", accentDark: "4ade80" },
        { id: "foldersync", icon: "sync", title: "文件夹同步", description: "双向/镜像同步预览、冲突裁决与覆盖前备份", accent: "059669", accentDark: "34d399" },
        { id: "text", icon: "text", title: "文本比较", description: "行级与字符级差异、语法高亮与编辑", accent: "7c3aed", accentDark: "a78bfa" },
        { id: "merge", icon: "merge", title: "三方文本合并", description: "基于基准文件解决左右冲突并输出", accent: "9333ea", accentDark: "c084fc" },
        { id: "foldermerge", icon: "foldermerge", title: "三方文件夹合并", description: "分析三方目录差异并安全输出", accent: "0d9488", accentDark: "2dd4bf" },
        { id: "image", icon: "image", title: "图像比较", description: "并排热力图、卷帘滑块与洋葱皮", accent: "db2777", accentDark: "f472b6" },
        { id: "archive", icon: "archive", title: "压缩包比较", description: "比对 ZIP/TAR/GZ/7z/RAR 条目与下钻内容比较", accent: "d97706", accentDark: "fbbf24" },
        { id: "table", icon: "table", title: "表格比较", description: "CSV / JSONL / HTML / XLSX / SQLite 关键列比对", accent: "0891b2", accentDark: "22d3ee" },
        { id: "executable", icon: "executable", title: "EXE / DLL 信息", description: "比对 PE 架构与版本资源元数据", accent: "475569", accentDark: "94a3b8" },
        { id: "media", icon: "media", title: "媒体标签", description: "比对音视频编码参数与元数据标签", accent: "e11d48", accentDark: "fb7185" },
        { id: "registry", icon: "registry", title: "注册表导出", description: "比对两个 .reg 文件的键、值与数据", accent: "4f46e5", accentDark: "818cf8" }
    ]

    RowLayout {
        anchors.fill: parent
        spacing: 0

        HomeSessionRail {
            Layout.preferredWidth: Math.max(232, Math.min(276, root.width * 0.24))
            bgRail: root.bgRail
            bgSubtle: root.bgSubtle
            bgPillActive: root.bgPillActive
            borderHairline: root.borderHairline
            textPrimary: root.textPrimary
            textSecondary: root.textSecondary
            textMuted: root.textMuted
            accent: root.accent
            iconMutedHex: root.iconMutedHex

            sessionSearchText: root.sessionSearchText
            selectedFolderFilter: root.selectedFolderFilter
            savedFolders: root.savedFolders
            filteredAutoSavedSessions: root.filteredAutoSavedSessions
            filteredSavedSessions: root.filteredSavedSessions
            savedSessionTreeRows: root.savedSessionTreeRows
            totalAutoSavedSessionCount: root.totalAutoSavedSessionCount
            totalSavedSessionCount: root.totalSavedSessionCount
            autoSavedSessionCount: root.autoSavedSessionCount
            savedSessionCount: root.savedSessionCount
            selectedSessionGroup: root.selectedSessionGroup
            selectedSessionIndex: root.selectedSessionIndex
            selectedSessionEntry: root.selectedSessionEntry

            onSearchTextEdited: text => root.sessionSearchText = text
            onFolderFilterSelected: folder => root.selectedFolderFilter = folder
            onFolderExpandedToggled: path => root.toggleFolderExpanded(path)
            onFolderBatchOpenRequested: path => root.openHomeSessionFolder(path)
            onSessionSelected: (group, idx) => root.selectHomeSession(group, idx)
            onSessionOpened: (group, sourceIndex) => root.openHomeSession(group, sourceIndex)
            onPinSessionRequested: sourceIndex => root.togglePinHomeSession(sourceIndex)
            onAssignFolderRequested: sourceIndex => root.promptHomeSessionFolder(sourceIndex)
            onUtilityActivated: workflowId => root.activateWorkflow(workflowId)
        }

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

                Item {
                    width: parent.width
                    implicitHeight: centeredCol.implicitHeight + 36

                    ColumnLayout {
                        id: centeredCol
                        width: Math.min(parent.width - 40, 960)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 18
                        spacing: 16

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Image {
                                objectName: "brandIcon"
                                Layout.preferredWidth: 26
                                Layout.preferredHeight: 26
                                source: "qrc:/app/app_icon_1024.png"
                                sourceSize.width: 52
                                sourceSize.height: 52
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                mipmap: true
                            }

                            Label {
                                text: "Compare 对比大师"
                                color: root.textPrimary
                                font.pixelSize: 17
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

                            Item { Layout.fillWidth: true }

                            Button {
                                id: clipboardCompareBtn
                                objectName: "homeClipboardCompareButton"
                                Layout.preferredHeight: 30
                                implicitWidth: clipBtnContent.implicitWidth + 18
                                activeFocusOnTab: true
                                Accessible.name: "剪贴板比较"
                                ToolTip.visible: hovered
                                ToolTip.text: "新建剪贴板文本比较，粘贴两段文本即时对比 (Ctrl+Shift+C)"
                                onClicked: root.activateWorkflow("clipboard")

                                background: Rectangle {
                                    radius: 7
                                    color: clipboardCompareBtn.hovered ? root.bgPillActive : root.bgCard
                                    border.width: 1
                                    border.color: clipboardCompareBtn.hovered ? root.accent : root.borderHairline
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

                            Rectangle {
                                objectName: "themeModeSwitcher"
                                Layout.preferredHeight: 30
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
                                            Layout.preferredHeight: 24
                                            implicitWidth: themeBtnContent.implicitWidth + 14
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
                                                    Layout.preferredWidth: 12
                                                    Layout.preferredHeight: 12
                                                    source: root.iconUrl(
                                                        themeBtn.modelData.icon,
                                                        themeBtn.active ? root.iconAccentHex : root.iconMutedHex)
                                                    sourceSize.width: 24
                                                    sourceSize.height: 24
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
                        }

                        HomeDropZone {
                            bgCard: root.bgCard
                            bgPillActive: root.bgPillActive
                            borderControl: root.borderControl
                            accent: root.accent
                            textPrimary: root.textPrimary
                            textSecondary: root.textSecondary
                            iconAccentHex: root.iconAccentHex
                            onUrlsDropped: urls => root.openDroppedUrls(urls)
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Label {
                                text: "常用比较"
                                color: root.textPrimary
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }

                            GridLayout {
                                objectName: "homePrimaryActions"
                                Layout.fillWidth: true
                                columns: centeredCol.width >= 760 ? 4 : 2
                                columnSpacing: 12
                                rowSpacing: 12

                                Repeater {
                                    model: [
                                        root.workflows[3],
                                        root.workflows[0],
                                        root.workflows[1],
                                        root.workflows[8]
                                    ]

                                    delegate: Button {
                                        id: primaryCard
                                        required property var modelData
                                        readonly property string cardAccent: root.darkMode
                                            ? modelData.accentDark : modelData.accent
                                        objectName: "homePrimaryAction_" + modelData.id
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 92
                                        activeFocusOnTab: true
                                        Accessible.name: "打开" + modelData.title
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
                                                Layout.preferredWidth: 38
                                                Layout.preferredHeight: 38
                                                radius: 10
                                                color: Qt.rgba(
                                                    parseInt(primaryCard.cardAccent.substring(0, 2), 16) / 255.0,
                                                    parseInt(primaryCard.cardAccent.substring(2, 4), 16) / 255.0,
                                                    parseInt(primaryCard.cardAccent.substring(4, 6), 16) / 255.0,
                                                    root.darkMode ? 0.18 : 0.11)

                                                Image {
                                                    anchors.centerIn: parent
                                                    width: 19
                                                    height: 19
                                                    source: root.iconUrl(primaryCard.modelData.icon, primaryCard.cardAccent)
                                                    sourceSize.width: 38
                                                    sourceSize.height: 38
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

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                text: "更多比较与合并工具"
                                color: root.textMuted
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }

                            GridLayout {
                                objectName: "homeStartList"
                                Layout.fillWidth: true
                                columns: centeredCol.width >= 760 ? 4 : (centeredCol.width >= 520 ? 3 : 2)
                                columnSpacing: 8
                                rowSpacing: 8

                                Repeater {
                                    model: [
                                        root.workflows[2],
                                        root.workflows[4],
                                        root.workflows[5],
                                        root.workflows[6],
                                        root.workflows[7],
                                        root.workflows[9],
                                        root.workflows[10],
                                        root.workflows[11]
                                    ]

                                    delegate: Button {
                                        id: sessionButton
                                        required property var modelData
                                        readonly property string itemAccent: root.darkMode
                                            ? modelData.accentDark : modelData.accent
                                        objectName: "workflowCard_" + modelData.id
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 36
                                        activeFocusOnTab: true
                                        Accessible.name: "新建" + modelData.title + "会话"
                                        ToolTip.visible: hovered
                                        ToolTip.text: modelData.description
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
                                            radius: 8
                                            color: sessionButton.down
                                                ? root.bgPillActive
                                                : (sessionButton.hovered ? root.bgCardHover : root.bgCard)
                                            border.width: sessionButton.hovered || sessionButton.activeFocus ? 1.5 : 1
                                            border.color: sessionButton.hovered || sessionButton.activeFocus
                                                ? "#" + sessionButton.itemAccent
                                                : root.borderHairline
                                        }

                                        contentItem: RowLayout {
                                            spacing: 8
                                            Image {
                                                Layout.leftMargin: 4
                                                Layout.preferredWidth: 15
                                                Layout.preferredHeight: 15
                                                source: root.iconUrl(
                                                    sessionButton.modelData.icon,
                                                    sessionButton.itemAccent)
                                                sourceSize.width: 30
                                                sourceSize.height: 30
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

                        HomeSessionDetailCard {
                            bgCard: root.bgCard
                            bgSubtle: root.bgSubtle
                            borderHairline: root.borderHairline
                            borderControl: root.borderControl
                            textPrimary: root.textPrimary
                            textSecondary: root.textSecondary
                            textMuted: root.textMuted
                            accent: root.accent
                            accentFill: root.accentFill
                            accentFillHover: root.accentFillHover
                            dangerText: root.dangerText
                            dangerBorder: root.dangerBorder
                            dangerBgHover: root.dangerBgHover

                            hasSelectedSession: root.hasSelectedSession
                            selectedSessionGroup: root.selectedSessionGroup
                            selectedSessionIndex: root.selectedSessionIndex
                            selectedSessionEntry: root.selectedSessionEntry

                            onOpenRequested: (group, sourceIndex) => root.openHomeSession(group, sourceIndex)
                            onEditRequested: (group, sourceIndex) => root.editHomeSession(group, sourceIndex)
                            onRenameRequested: (sourceIndex, newTitle) => root.renameHomeSession(sourceIndex, newTitle)
                            onLockRequested: (sourceIndex, locked) => root.lockHome(sourceIndex, locked)
                            onDeleteRequested: sourceIndex => root.removeHomeSession(sourceIndex)
                        }
                    }
                }
            }
        }
    }
}
