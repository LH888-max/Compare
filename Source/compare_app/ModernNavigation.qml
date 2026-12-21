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

        // Pinned section at top for quick access
        const pinned = list.filter(e => Boolean(e.pinned))
        if (pinned.length > 0) {
            rows.push({ kind: "section", label: "已置顶", count: pinned.length, depth: 0, path: "__pinned__" })
            for (let i = 0; i < pinned.length; ++i) {
                rows.push({ kind: "session", entry: pinned[i], depth: 0, flatIndex: flatIdx++, pinnedRow: true })
            }
        }

        // Build multi-level folder tree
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

        // Left sidebar: dedicated to recent & saved sessions
        Rectangle {
            id: homeSessionRail
            objectName: "homeSessionRail"
            Layout.preferredWidth: Math.max(232, Math.min(276, root.width * 0.24))
            Layout.fillHeight: true
            color: root.bgRail

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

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
                        radius: 8
                        color: root.bgSubtle
                        border.width: sessionSearchField.activeFocus ? 1.5 : 1
                        border.color: sessionSearchField.activeFocus ? root.accent : root.borderHairline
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
                            color: root.textMuted
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            Layout.topMargin: 4
                            Layout.leftMargin: 6
                        }
                        Label {
                            objectName: "homeAutoSavedSessionsEmpty"
                            Layout.fillWidth: true
                            Layout.leftMargin: 8
                            visible: root.autoSavedSessionCount === 0
                            text: root.totalAutoSavedSessionCount > 0
                                ? "没有匹配的自动保存会话" : "尚无自动保存会话"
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
                                    Layout.preferredHeight: 32
                                    highlighted: selected
                                    activeFocusOnTab: true
                                    Accessible.name: "选择自动保存会话 " + modelData.title
                                    ToolTip.visible: hovered
                                    ToolTip.text: modelData.subtitle
                                    onClicked: root.selectHomeSession("auto", index)
                                    onDoubleClicked: root.openHomeSession("auto", modelData.sourceIndex)
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                            root.selectHomeSession("auto", index)
                                            root.openHomeSession("auto", modelData.sourceIndex)
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_Space) {
                                            root.selectHomeSession("auto", index)
                                            event.accepted = true
                                        }
                                    }

                                    background: Rectangle {
                                        radius: 7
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

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            Layout.bottomMargin: 2
                            Layout.preferredHeight: 1
                            color: root.borderHairline
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 6
                            Layout.rightMargin: 4
                            spacing: 4
                            Label {
                                text: "保存的会话"
                                color: root.textMuted
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                            Button {
                                id: pinSessionButton
                                objectName: "homeSessionPinButton"
                                visible: root.selectedSessionGroup === "saved" && root.selectedSessionEntry !== null
                                Layout.preferredHeight: 22
                                text: root.selectedSessionEntry && root.selectedSessionEntry.pinned ? "取消置顶" : "置顶"
                                font.pixelSize: 10
                                background: Rectangle {
                                    radius: 5
                                    color: pinSessionButton.hovered ? root.bgPillActive : root.bgSubtle
                                    border.color: root.borderHairline
                                    border.width: 1
                                }
                                contentItem: Label {
                                    text: pinSessionButton.text
                                    color: root.textPrimary
                                    font.pixelSize: 10
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    leftPadding: 6
                                    rightPadding: 6
                                }
                                onClicked: {
                                    if (root.selectedSessionEntry) {
                                        root.togglePinHomeSession(root.selectedSessionEntry.sourceIndex)
                                    }
                                }
                            }
                            Button {
                                id: folderAssignButton
                                objectName: "homeSessionFolderButton"
                                visible: root.selectedSessionGroup === "saved" && root.selectedSessionEntry !== null
                                Layout.preferredHeight: 22
                                text: "分组"
                                font.pixelSize: 10
                                background: Rectangle {
                                    radius: 5
                                    color: folderAssignButton.hovered ? root.bgPillActive : root.bgSubtle
                                    border.color: root.borderHairline
                                    border.width: 1
                                }
                                contentItem: Label {
                                    text: folderAssignButton.text
                                    color: root.textPrimary
                                    font.pixelSize: 10
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    leftPadding: 6
                                    rightPadding: 6
                                }
                                onClicked: {
                                    if (root.selectedSessionEntry) {
                                        root.promptHomeSessionFolder(root.selectedSessionEntry.sourceIndex)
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
                            visible: root.savedFolders.length > 1
                            Button {
                                id: allFoldersPill
                                height: 22
                                text: "全部"
                                font.pixelSize: 10
                                checkable: true
                                checked: root.selectedFolderFilter.length === 0
                                background: Rectangle {
                                    radius: 5
                                    color: allFoldersPill.checked
                                        ? root.bgPillActive
                                        : (allFoldersPill.hovered ? root.bgSubtle : "transparent")
                                    border.color: allFoldersPill.checked ? root.accent : root.borderHairline
                                    border.width: 1
                                }
                                contentItem: Label {
                                    text: allFoldersPill.text
                                    color: allFoldersPill.checked ? root.accent : root.textPrimary
                                    font.pixelSize: 10
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    leftPadding: 6
                                    rightPadding: 6
                                }
                                onClicked: root.selectedFolderFilter = ""
                            }
                            Repeater {
                                model: root.savedFolders
                                delegate: Button {
                                    id: folderFilterPill
                                    required property string modelData
                                    height: 22
                                    text: modelData
                                    font.pixelSize: 10
                                    checkable: true
                                    checked: root.selectedFolderFilter === modelData
                                    background: Rectangle {
                                        radius: 5
                                        color: folderFilterPill.checked
                                            ? root.bgPillActive
                                            : (folderFilterPill.hovered ? root.bgSubtle : "transparent")
                                        border.color: folderFilterPill.checked ? root.accent : root.borderHairline
                                        border.width: 1
                                    }
                                    contentItem: Label {
                                        text: folderFilterPill.text
                                        color: folderFilterPill.checked ? root.accent : root.textPrimary
                                        font.pixelSize: 10
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        leftPadding: 6
                                        rightPadding: 6
                                    }
                                    onClicked: root.selectedFolderFilter = modelData
                                }
                            }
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
                                model: root.savedSessionTreeRows

                                delegate: Item {
                                    id: treeRowDelegate
                                    required property var modelData
                                    readonly property string rowKind: modelData.kind
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: rowKind === "section" ? 22 : (rowKind === "folder" ? 26 : 30)

                                    // Section label (e.g. 已置顶)
                                    Label {
                                        visible: treeRowDelegate.rowKind === "section"
                                        anchors.fill: parent
                                        anchors.leftMargin: 6
                                        text: treeRowDelegate.rowKind === "section"
                                            ? (treeRowDelegate.modelData.label + " (" + treeRowDelegate.modelData.count + ")")
                                            : ""
                                        color: root.accent
                                        font.pixelSize: 10
                                        font.weight: Font.DemiBold
                                        verticalAlignment: Text.AlignVCenter
                                    }

                                    // Multi-level collapsible folder row with batch open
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
                                            onClicked: root.toggleFolderExpanded(treeRowDelegate.modelData.path)
                                            background: Rectangle {
                                                radius: 6
                                                color: folderToggleBtn.hovered ? root.bgSubtle : "transparent"
                                            }
                                            contentItem: Label {
                                                leftPadding: 6
                                                text: treeRowDelegate.rowKind === "folder"
                                                    ? ((treeRowDelegate.modelData.expanded ? "▾ " : "▸ ")
                                                       + treeRowDelegate.modelData.name
                                                       + " (" + treeRowDelegate.modelData.count + ")")
                                                    : ""
                                                color: root.textSecondary
                                                font.pixelSize: 11
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                        }

                                        Button {
                                            id: folderBatchOpenBtn
                                            objectName: treeRowDelegate.rowKind === "folder"
                                                ? ("homeSessionFolderOpen_" + treeRowDelegate.modelData.path) : ""
                                            Layout.preferredHeight: 20
                                            text: "打开"
                                            ToolTip.visible: hovered
                                            ToolTip.text: "批量打开此分组（含子分组）下的全部会话"
                                            onClicked: root.openHomeSessionFolder(treeRowDelegate.modelData.path)
                                            background: Rectangle {
                                                radius: 4
                                                color: folderBatchOpenBtn.hovered ? root.bgPillActive : root.bgSubtle
                                                border.color: root.borderHairline
                                                border.width: 1
                                            }
                                            contentItem: Label {
                                                text: folderBatchOpenBtn.text
                                                color: root.textSecondary
                                                font.pixelSize: 10
                                                leftPadding: 5
                                                rightPadding: 5
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                        }
                                    }

                                    // Session leaf row
                                    Button {
                                        id: savedSessionButton
                                        visible: treeRowDelegate.rowKind === "session"
                                        readonly property var entry: treeRowDelegate.rowKind === "session"
                                            ? treeRowDelegate.modelData.entry : ({})
                                        readonly property int flatIndex: treeRowDelegate.rowKind === "session"
                                            ? treeRowDelegate.modelData.flatIndex : -1
                                        readonly property bool selected: root.selectedSessionGroup === "saved"
                                            && root.selectedSessionEntry !== null
                                            && entry.sourceIndex === root.selectedSessionEntry.sourceIndex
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
                                            const idx = root.filteredSavedSessions.indexOf(entry)
                                            root.selectHomeSession("saved", idx >= 0 ? idx : 0)
                                        }
                                        onDoubleClicked: {
                                            if (entry.available)
                                                root.openHomeSession("saved", entry.sourceIndex)
                                        }
                                        Keys.onPressed: event => {
                                            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                                const idx = root.filteredSavedSessions.indexOf(entry)
                                                root.selectHomeSession("saved", idx >= 0 ? idx : 0)
                                                if (entry.available)
                                                    root.openHomeSession("saved", entry.sourceIndex)
                                                event.accepted = true
                                            } else if (event.key === Qt.Key_Space) {
                                                const idx = root.filteredSavedSessions.indexOf(entry)
                                                root.selectHomeSession("saved", idx >= 0 ? idx : 0)
                                                event.accepted = true
                                            }
                                        }

                                        background: Rectangle {
                                            radius: 7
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
                                            text: treeRowDelegate.rowKind === "session"
                                                ? ((savedSessionButton.entry.pinned ? "★ " : "")
                                                   + (savedSessionButton.entry.locked ? "[锁定] " : "")
                                                   + savedSessionButton.entry.title)
                                                : ""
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
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: root.borderHairline
                }

                // Compact bottom utility actions
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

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
                            Layout.preferredHeight: 30
                            activeFocusOnTab: true
                            Accessible.name: modelData.text
                            onClicked: root.activateWorkflow(modelData.id)

                            background: Rectangle {
                                radius: 6
                                color: railFooterBtn.down
                                    ? root.bgPillActive
                                    : (railFooterBtn.hovered ? root.bgSubtle : "transparent")
                            }
                            contentItem: RowLayout {
                                spacing: 5
                                Item { Layout.fillWidth: true }
                                Image {
                                    Layout.preferredWidth: 13
                                    Layout.preferredHeight: 13
                                    source: root.iconUrl(railFooterBtn.modelData.icon, root.iconMutedHex)
                                    sourceSize.width: 26
                                    sourceSize.height: 26
                                    smooth: true
                                }
                                Label {
                                    text: railFooterBtn.modelData.text
                                    color: root.textSecondary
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
                color: root.borderHairline
            }
        }

        // Right primary workspace (centered max-width 960px for 1080p & 2K balance)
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

                        // Minimal welcome row (no redundant stacked top bar)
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

                        // Soft dashed Hero Drag & Drop zone
                        Rectangle {
                            id: dropZone
                            objectName: "homeDropHint"
                            Layout.fillWidth: true
                            Layout.preferredHeight: 92
                            radius: 12
                            color: homeDropArea.containsDrag ? root.bgPillActive : root.bgCard

                            Canvas {
                                id: dashedBorder
                                anchors.fill: parent
                                property color strokeColor: homeDropArea.containsDrag ? root.accent : root.borderControl
                                property real strokeWidth: homeDropArea.containsDrag ? 2.0 : 1.25
                                onStrokeColorChanged: requestPaint()
                                onStrokeWidthChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                onPaint: {
                                    const ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    ctx.save()
                                    ctx.strokeStyle = strokeColor
                                    ctx.lineWidth = strokeWidth
                                    ctx.setLineDash([6, 4])
                                    const r = 12
                                    const pad = strokeWidth
                                    const w = Math.max(0, width - pad * 2)
                                    const h = Math.max(0, height - pad * 2)
                                    ctx.beginPath()
                                    ctx.moveTo(pad + r, pad)
                                    ctx.lineTo(pad + w - r, pad)
                                    ctx.arcTo(pad + w, pad, pad + w, pad + r, r)
                                    ctx.lineTo(pad + w, pad + h - r)
                                    ctx.arcTo(pad + w, pad + h, pad + w - r, pad + h, r)
                                    ctx.lineTo(pad + r, pad + h)
                                    ctx.arcTo(pad, pad + h, pad, pad + h - r, r)
                                    ctx.lineTo(pad, pad + r)
                                    ctx.arcTo(pad, pad, pad + r, pad, r)
                                    ctx.closePath()
                                    ctx.stroke()
                                    ctx.restore()
                                }
                            }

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
                                        text: "拖放两个文件或两个文件夹立即开始比较"
                                        color: homeDropArea.containsDrag ? root.accent : root.textPrimary
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                    Label {
                                        text: "自动识别文本、文件夹、表格、图片、归档或二进制类型 · 按 Ctrl+K 唤出全局命令面板"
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

                        // Primary 4 quick-start cards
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

                        // Secondary workflows grid (no duplication with primary 4 cards)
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

                        // Selected Session Detail Card
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: sessionCardCol.implicitHeight + 28
                            radius: 10
                            color: root.bgCard
                            border.width: 1
                            border.color: root.borderHairline

                            ColumnLayout {
                                id: sessionCardCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Label {
                                        objectName: "homeSelectedSessionTitle"
                                        text: root.hasSelectedSession
                                            ? root.selectedSessionEntry.title : "选择或新建会话"
                                        color: root.textPrimary
                                        font.pixelSize: 15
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
                                        ? root.selectedSessionEntry.type : "从左侧列表选择最近会话继续，或直接拖入两个文件/文件夹发起比较。"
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
                                            text: root.hasSelectedSession && root.selectedSessionEntry.leftPath
                                                ? "左：" + root.selectedSessionEntry.leftPath : "左：—"
                                            color: root.textPrimary
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                        }
                                        Label {
                                            objectName: "homeSelectedRightPath"
                                            Layout.fillWidth: true
                                            text: root.hasSelectedSession && root.selectedSessionEntry.rightPath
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
                                        implicitWidth: 88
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
                                                : (openSessionBtn.hovered ? root.accentFillHover : root.accentFill)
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
                                        Connections {
                                            target: root
                                            function onSelectedSessionIndexChanged() {
                                                sessionNameEdit.text = root.hasSelectedSession
                                                    ? root.selectedSessionEntry.title : ""
                                            }
                                            function onSelectedSessionGroupChanged() {
                                                sessionNameEdit.text = root.hasSelectedSession
                                                    ? root.selectedSessionEntry.title : ""
                                            }
                                        }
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
                    }
                }
            }
        }
    }
}
